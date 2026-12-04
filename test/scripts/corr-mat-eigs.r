
library(png)

num.eigs <- 40

pic <- readPNG("..\\data\\_lena256.png")[,,1]

cor.pic <- cor(pic)
cor.pic.eigs <- eigen(cor.pic)

eigs.str <- sprintf("%.6ff", cor.pic.eigs$values[1:num.eigs])
cat(sprintf("float[] expected = new float[%i] {%s};",
    num.eigs,
    paste(eigs.str, collapse=", ")))