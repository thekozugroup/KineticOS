#pragma once

#include "fmf_ui.h"

typedef struct FmfMenuView FmfMenuView;

FmfMenuView* fmf_menu_view_alloc(void);
void fmf_menu_view_free(FmfMenuView* instance);
View* fmf_menu_view_get_view(FmfMenuView* instance);

/** Labels must stay valid while the view is shown. At most five rows fit. */
void fmf_menu_view_set_items(
    FmfMenuView* instance,
    const char* title,
    const char* const* labels,
    size_t count);
void fmf_menu_view_set_selected(FmfMenuView* instance, size_t index);

/** OK sends the selected row index as the event. */
void fmf_menu_view_set_callback(FmfMenuView* instance, FmfViewCallback callback, void* context);
