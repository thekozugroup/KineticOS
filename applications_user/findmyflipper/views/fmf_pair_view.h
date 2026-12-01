#pragma once

#include "fmf_ui.h"

typedef struct FmfPairView FmfPairView;

FmfPairView* fmf_pair_view_alloc(void);
void fmf_pair_view_free(FmfPairView* instance);
View* fmf_pair_view_get_view(FmfPairView* instance);

/** Return to the first page. OK steps through the pages inside the view. */
void fmf_pair_view_reset(FmfPairView* instance, bool has_identity);
