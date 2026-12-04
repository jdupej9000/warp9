
library(png)

pic <- readPNG("..\\data\\_lena256.png")[,,1]
pca <- prcomp(pic)
