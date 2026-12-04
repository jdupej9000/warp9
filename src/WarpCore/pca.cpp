#include "pca.h"
#include "impl/pca_impl.h"


using namespace warpcore::impl;

extern "C" WCEXPORT int pca_fit(pcainfo* pca, const void** data, const void* allow, void* mean_pcs, void* var)
{
	// mean_pcs holds the mean and the principal components - dimension is (1 + n) * m, no padding
	// allow is a bitfield - **bits** predicate rows of data. This can be nullpts, in which case it is assumed that all rows are enabled.
	// var holds the proportion of explained variance and can be nullptr to forgo calculating it.
	if (pca == NULL || data == NULL || mean_pcs == NULL)
		return WCORE_INVALID_ARGUMENT;

	// TODO: allow!

	float* mean = (float*)mean_pcs;
	float* pcs = mean + pca->m;
	int status = 0;
	int nvalid = pca_make_pcs((const float**)data, pca->m, pca->n, pca->npcs, (float*)var, pcs, mean, status);

	pca->num_valid = nvalid;
	pca->status = status;

	return WCORE_OK;
}

extern "C" WCEXPORT int pca_data_to_scores(pcainfo* pca, const void* data, const void* pcs, const void* allow, void* scores)
{
	if (pca == NULL || data == NULL || pcs == NULL || scores == NULL)
		return WCORE_INVALID_ARGUMENT;

	int m = pca->m;
	int n = pca->n;
	pca_make_scores((const float*)data, (const float*)pcs, (const float*)pcs + m, allow, n, m, (float*)scores);

	return WCORE_OK;
}

extern "C" WCEXPORT int pca_scores_to_data(pcainfo* pca, const void* scores, const void* pcs, void* data)
{
	if (pca == NULL || data == NULL || pcs == NULL || scores == NULL)
		return WCORE_INVALID_ARGUMENT;

	int m = pca->m;
	int n = pca->n;
	pca_predict((const float*)scores, (const float*)pcs, (const float*)pcs + m, n, m, (float*)data);

	return WCORE_OK;
}