# warp9 Change Log

## Unreleased
- Added an ARM64 build of WarpCore, the libraries, Warp9 and Warp9Cli.
- Optimization paths (avx2 and avx512) in WarpCore are now separated in compile time.
- Fixed CSV export of non-square matrices, such as PCA scores, which wrote wrong values.
- Added original CPD initialization with eigenvectors (Myronenko 2010).
- Rewrote high-dimensional PCA, uses low-rank decomposition if appropriate.
- Multiple testing corrections for t-test visualizations in Compare groups.
- Changed default CPD configuration.
- Fixed PCA scores that could be wrong or mixed up between specimens.
- Fixed wireframe display.

## 0.0.2
Initial release.
