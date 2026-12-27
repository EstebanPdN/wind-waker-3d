# OpenDSP

Open-source replacement for the program of the 3DS's sound chip, by Cellenseres:
https://github.com/Cellenseres/OpenDSP, commit `781c8a3bf22f3d661b304f309526fb19120caf80`.
`opendsp.cdc` is `firmware/opendsp.cdc` of that commit, unchanged (202,196 bytes, SHA-256
`1d4f126106e1715eed63393f9787d4fa796412bc60292a23b31b4b6650ca1ab4`). BSD-2-Clause, see `LICENSE`; the licence and the
notice of minimp3, which it contains, lie beside it.

The port uses it on consoles without `sdmc:/3ds/dspfirm.cdc` (the console's own program, which its owner can dump), so
that there is sound without another file. Only the ordinary NDSP interface of libctru is used.
