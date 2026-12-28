# warp9 Change Log

## Unreleased
- Added an ARM64 build of WarpCore, the libraries and Warp9Cli. The Warp9 application remains x64 only.
- WarpCore is now built as WarpCore-avx2.dll and WarpCore-avx512.dll. The one that suits the CPU is loaded at startup.
- Fixed CSV export of non-square matrices, such as PCA scores, which wrote wrong values.
- Added original CPD initialization with eigenvectors (Myronenko 2010).
- Rewrote high-dimensional PCA, uses low-rank decomposition if appropriate.
- Multiple testing corrections for t-test visualizations in Compare groups.
- Changed default CPD configuration.
- Fixed PCA scores that could be wrong or mixed up between specimens. PCAs created with 0.0.2 should be recomputed.

## 0.0.2
Initial release.
