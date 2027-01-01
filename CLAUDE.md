# Notes for agents

- Read README.md; "Building" covers setup.
- The `N` and `M` voices (the Yamaha P-85's E.Piano 2 and Grand Piano 2)
  depend on files that are deliberately not in git:
  `samples/p85-epiano2/p85-epiano2.sf2` and
  `samples/p85-gpiano2/p85-gpiano2.sf2`, built by `p85-sf2.py` and
  `p85-gpiano2-sf2.py` from recordings kept in Jeff's Google Drive (the
  second then spliced by `gp2-hybrid-sf2.py` with a P-121 Piano variation 1
  soundfont below B2).  To get
  them working on a new computer, follow "On a new computer: the P-85 voices"
  in README.md.
- The drum's DTX500 kits are the same: `samples/dtx500/dtx500.sf2`, built by
  `dtx500-sf2.py` from the recordings beside it.
- So are the recordings the drum's Feet, Claps and Spoons play:
  `samples/feet-extras/feet-extras.sf2`, built by `feet-extras-sf2.py` (which
  needs mosqito too) from Jeff's own recording beside it.  Not Yamaha's, but
  not in git either.
- Never commit anything under `samples/`, and never put it into Jammer.app,
  Jammer.zip or anything else handed out: Yamaha allows copies of its sounds
  for personal use only.
