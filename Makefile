FLUIDSYNTH := $(shell brew --prefix fluid-synth 2>/dev/null)

# The whistle bass is whistle-synth's engine, compiled unchanged from that
# repo rather than copied in here -- copies drift, and both of these live side
# by side in ~/code.  Point this elsewhere if it doesn't.
WHISTLE_DIR ?= ../whistle-synth
WHISTLE_SRCS := $(WHISTLE_DIR)/pitch.c $(WHISTLE_DIR)/synth.c \
                $(WHISTLE_DIR)/engine.c
WHISTLE_OBJS := whistle-build/pitch.o whistle-build/synth.o \
                whistle-build/engine.o
WHISTLE_HDRS := $(WHISTLE_DIR)/pitch.h $(WHISTLE_DIR)/synth.h \
                $(WHISTLE_DIR)/engine.h

whistle-build/%.o: $(WHISTLE_DIR)/%.c $(WHISTLE_HDRS)
	@test -d $(WHISTLE_DIR) || \
	  { echo "no whistle-synth at $(WHISTLE_DIR); set WHISTLE_DIR"; exit 1; }
	@mkdir -p whistle-build
	clang -c $< -o $@ -I$(WHISTLE_DIR) -std=c11 -Wall -O2

SOUNDFONT := FluidR3_GM.sf2
# Debian's fluid-soundfont-gm package.  Grabs whatever the current version in
# the pool is.
SOUNDFONT_POOL := http://deb.debian.org/debian/pool/main/f/fluid-soundfont/

# macapi.h and the files it's made of.
MACAPI := macapi.h sweeps.h breathperc.h feet.h builds.h wind.h wind-voices.h windchannel.h svf.h vsllink.h rigmode.h \
          mixsources.h \
          common.h

MAC_SRCS := jammer-mac.m $(MACAPI) keylayout.h keypad.h fkeys.h render.h recparts.h \
            jammermidilib.h voices.h common.h whistle.h whistleinput.h talkbox.h talkboxmatch.h vsllink.h \
            breathmic.h voicefx.h mandolin.h \
            speech.h speechwords.h speechgate.h speechtiming.h speechland.h numrec.h numtrain.h numheard.h \
            Info.plist

# The speech recognizer's dictionary; how it's built is below.  Named here,
# above the rules that depend on it, since make expands a rule's
# prerequisites as it reads them.
SPEECH_MODEL := speech-model.bin

jammer-mac: $(MAC_SRCS) $(WHISTLE_OBJS)
	@test -n "$(FLUIDSYNTH)" || \
	  { echo "fluidsynth not found; run: brew install fluid-synth"; exit 1; }
	clang jammer-mac.m $(WHISTLE_OBJS) -o jammer-mac \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -I$(WHISTLE_DIR) \
	  -framework Cocoa -framework CoreMIDI -framework Carbon -framework IOKit \
	  -framework AudioToolbox -framework CoreAudio \
	  -framework Speech -framework AVFoundation \
	  -Wl,-sectcreate,__TEXT,__info_plist,Info.plist \
	  -fobjc-arc -std=gnu11 -Wall -O2

$(SOUNDFONT):
	rm -rf sf2-tmp && mkdir sf2-tmp
	deb=$$(curl -sf $(SOUNDFONT_POOL) \
	         | grep -o 'fluid-soundfont-gm_[^"]*_all\.deb' \
	         | sort -V | tail -n 1) && \
	  echo "fetching $$deb" && \
	  curl -Lf --progress-bar -o sf2-tmp/gm.deb "$(SOUNDFONT_POOL)$$deb"
	cd sf2-tmp && ar x gm.deb && tar xf data.tar.*
	mv sf2-tmp/usr/share/sounds/sf2/$(SOUNDFONT) $(SOUNDFONT)
	rm -rf sf2-tmp

soundfont: $(SOUNDFONT)

# Run straight out of the source directory.
run-mac: jammer-mac $(SOUNDFONT) $(SPEECH_MODEL) speechcompile
	./jammer-mac

# Jammer.app is self-contained: it carries the soundfont and its own copies of
# libfluidsynth and everything that links against, so it runs on a Mac with no
# homebrew installed.
APP := Jammer.app
app: jammer-mac $(SOUNDFONT) $(SPEECH_MODEL) speechcompile
	rm -rf $(APP)
	mkdir -p $(APP)/Contents/MacOS $(APP)/Contents/Resources \
	         $(APP)/Contents/Frameworks
	cp jammer-mac $(APP)/Contents/MacOS/jammer
	cp speechcompile $(APP)/Contents/MacOS/
	cp $(SOUNDFONT) $(SPEECH_MODEL) $(APP)/Contents/Resources/
	cp Info.plist $(APP)/Contents/
	./vendor-dylibs.sh $(APP)
	for lib in $(APP)/Contents/Frameworks/*; do \
	  codesign --force --sign - $$lib; done
	codesign --force --sign - --entitlements speechcompile.entitlements \
	  $(APP)/Contents/MacOS/speechcompile
	codesign --force --sign - $(APP)
	@echo "built $(APP)"

# Jammer.zip, for handing out: Jammer.app signed with a Developer ID,
# notarized and stapled.  See dist.sh for what that needs, once.
dist: app jammer.entitlements dist.sh
	./dist.sh

clean-mac:
	rm -rf jammer-mac $(APP) audition pads speechphrases speechmodel \
	  speechcompile $(SPEECH_MODEL) kitlevels whistlelevels whistle-build numrec-eval liveval \
	  breathmic-eval voicefx-levels mandolin-levels windlevels

# Hear the soundfont's drum sounds one at a time; see the top of audition.c.
audition: audition.c $(MACAPI) common.h
	@test -n "$(FLUIDSYNTH)" || \
	  { echo "fluidsynth not found; run: brew install fluid-synth"; exit 1; }
	clang audition.c -o audition \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -framework CoreFoundation \
	  -std=gnu11 -Wall -O2

# The speech recognizer's dictionary: every phrase it should expect, printed
# from the jammer's own tables, made into training data for a custom language
# model.  See speechmodel.swift.
speechphrases: speechphrases.c $(MAC_SRCS) $(WHISTLE_OBJS)
	clang speechphrases.c $(WHISTLE_OBJS) -o speechphrases \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -I$(WHISTLE_DIR) \
	  -framework Carbon -framework IOKit \
	  -framework AudioToolbox -framework CoreAudio -std=gnu11 -Wall -w

speechmodel: speechmodel.swift
	swiftc -O speechmodel.swift -o speechmodel

# And what compiles it on the Mac that runs jammer, from inside the App
# Sandbox, which macOS 27.2 insists on: its Info.plist linked in, for the
# bundle identifier its container is named after, and signed with the
# sandbox entitlement.  See speechcompile.swift.
speechcompile: speechcompile.swift speechcompile.plist speechcompile.entitlements
	swiftc -O speechcompile.swift -o speechcompile \
	  -Xlinker -sectcreate -Xlinker __TEXT -Xlinker __info_plist \
	  -Xlinker speechcompile.plist
	codesign --force --sign - --entitlements speechcompile.entitlements \
	  speechcompile

$(SPEECH_MODEL): speechphrases speechmodel
	./speechphrases | ./speechmodel $(SPEECH_MODEL)

# How well the fast number recognizer does on your recordings; see the top of
# numrec-eval.c.
numrec-eval: numrec-eval.c numrec.h
	clang numrec-eval.c -o numrec-eval -std=gnu11 -Wall -O2

# Replays VSL Mixer recordings of calling numbers through the fast recognizer
# and the landing rule; see the top of liveval.c.
liveval: liveval.c numrec.h speechtiming.h recparts.h
	clang liveval.c -o liveval -std=gnu11 -Wall -O2

# Hear pads as the drone bass and drone chord would play them; see the top
# of pads.c.
pads: pads.c $(MACAPI) jammermidilib.h voices.h common.h loudness.h
	@test -n "$(FLUIDSYNTH)" || \
	  { echo "fluidsynth not found; run: brew install fluid-synth"; exit 1; }
	clang pads.c -o pads \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -framework CoreFoundation \
	  -std=gnu11 -Wall -O2

# Are the kits at the same perceived volume?  See the top of kitlevels.c.
kitlevels: kitlevels.c loudness.h jammermidilib.h voices.h common.h $(MACAPI)
	@test -n "$(FLUIDSYNTH)" || \
	  { echo "fluidsynth not found; run: brew install fluid-synth"; exit 1; }
	clang kitlevels.c -o kitlevels \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -std=gnu11 -Wall -O2

# Do the whistle's breath voices breathe for blowing and whistling, and not
# for the spoken chord numbers?  See the top of breathmic-eval.c.
breathmic-eval: breathmic-eval.c breathmic.h svf.h common.h $(WHISTLE_OBJS)
	clang breathmic-eval.c $(WHISTLE_OBJS) -o breathmic-eval \
	  -I$(WHISTLE_DIR) -std=gnu11 -Wall -O2

# Do the whistle's vocal effects sit where the vocoder does?  See the top of
# voicefx-levels.c.
voicefx-levels: voicefx-levels.c voicefx.h loudness.h $(MAC_SRCS) \
                $(WHISTLE_OBJS)
	clang voicefx-levels.c $(WHISTLE_OBJS) -o voicefx-levels \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -I$(WHISTLE_DIR) \
	  -framework Carbon -framework IOKit \
	  -framework AudioToolbox -framework CoreAudio -std=gnu11 -Wall -O2 -w

# Do the mandolin's effects sit where the mandolin does, on real playing?
# See the top of mandolin-levels.c.
mandolin-levels: mandolin-levels.c mandolin.h loudness.h $(MAC_SRCS) \
                 $(WHISTLE_OBJS)
	clang mandolin-levels.c $(WHISTLE_OBJS) -o mandolin-levels \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -I$(WHISTLE_DIR) \
	  -framework Carbon -framework IOKit \
	  -framework AudioToolbox -framework CoreAudio -std=gnu11 -Wall -O2 -w

# Is the whistle at the same perceived volume as the endpoints it plays
# beside?  See the top of whistlelevels.c.
whistlelevels: whistlelevels.c loudness.h jammermidilib.h voices.h common.h \
               $(MACAPI) $(WHISTLE_OBJS)
	@test -n "$(FLUIDSYNTH)" || \
	  { echo "fluidsynth not found; run: brew install fluid-synth"; exit 1; }
	clang whistlelevels.c $(WHISTLE_OBJS) -o whistlelevels \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -I$(WHISTLE_DIR) \
	  -std=gnu11 -Wall -O2

# Are the Wind's voices as loud as each other?  See the top of windlevels.c.
windlevels: windlevels.c wind.h wind-voices.h loudness.h
	clang windlevels.c -o windlevels -std=gnu11 -Wall -O2

.PHONY: soundfont run-mac app dist clean-mac test-mac

test-mac: test-keypad.c test-startup.c kitlevels.c windlevels.c loudness.h \
          $(MAC_SRCS) keypad.h $(WHISTLE_OBJS) jammer-mac test-render.py \
          test-render.golden
	clang test-keypad.c $(WHISTLE_OBJS) -o /tmp/jammer-test-keypad \
	  -I$(FLUIDSYNTH)/include -L$(FLUIDSYNTH)/lib -lfluidsynth \
	  -I$(WHISTLE_DIR) \
	  -framework Carbon -framework IOKit \
	  -framework AudioToolbox -framework CoreAudio -std=gnu11 -Wall
	/tmp/jammer-test-keypad
	clang test-startup.c -o /tmp/jammer-test-startup -I. -std=gnu11 -w
	/tmp/jammer-test-startup
	$(MAKE) kitlevels
	./kitlevels --check
	$(MAKE) windlevels
	./windlevels --check
	$(MAKE) pads
	./pads --check
	python3 test-render.py
