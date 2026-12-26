# warp9 Change Log

## Unreleased
- Fixed CSV export of non-square matrices, such as PCA scores, which wrote wrong values.
- Added original CPD initialization with eigenvectors (Myronenko 2010).
- Rewrote high-dimensional PCA, uses low-rank decomposition if appropriate.
- Multiple testing corrections for t-test visualizations in Compare groups.
- Changed default CPD configuration.

## 0.0.2
Initial release.
