#include "UpdateScreen.h"

#include "Fonts.h"
#include "Ui.h"
#include "shared_ui.hpp"

namespace UpdateScreen {

void scene(Gfx &g, const void *p)
{
    static const char *const kTitle[] = {"",
                                         "Main board: copying",
                                         "Main board: restarting",
                                         "Main board: checking",
                                         "Front panel: copying",
                                         "Updated",
                                         "Update failed",
                                         "Front panel: restarting",
                                         "Front panel: checking"};
    const Now &n = *static_cast<const Now *>(p);
    g.clear(Ui::kGround);
    const bool end = n.upd == UiShare::kUpdDone || n.upd == UiShare::kUpdFailed;
    (void)Ui::put(g, 60, 124, kTitle[n.upd <= UiShare::kUpdPanelTrial ? n.upd : 0u], Fonts::kText,
                  n.upd == UiShare::kUpdFailed ? Ui::kDanger : Ui::kText);
    if (end) {
        return;
    }
    const uint8_t pct = n.pct > 100u ? 100u : n.pct;
    g.fill(60, 152, 360, 14, Ui::kRule);
    g.fill(60, 152, pct * 18 / 5, 14, Ui::kAccent);
    char    t[5];
    uint8_t k = 0;
    if (pct >= 100u) {
        t[k++] = '1';
    }
    if (pct >= 10u) {
        t[k++] = (char)('0' + pct / 10u % 10u);
    }
    t[k++] = (char)('0' + pct % 10u);
    t[k++] = '%';
    t[k]   = '\0';
    (void)Ui::put(g, 60, 194, t, Fonts::kText, Ui::kText);
    (void)Ui::put(g, 60, 240, "Do not switch off", Fonts::kText, Ui::kMuted);
}

}  // namespace UpdateScreen
