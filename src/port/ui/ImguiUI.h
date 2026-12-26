#pragma once
#include <libultraship/libultraship.h>

namespace GameUI {
    void SetupGuiElements();
    // @quest: instead of SetupGuiElements when there is no game data on the headset (only there: VR_STANDALONE)
    void SetupGameDataNote(bool unreadable);
    void Destroy();
}

class GameMenuBar : public Ship::GuiMenuBar {
  public:
    using Ship::GuiMenuBar::GuiMenuBar;
  protected:
    void DrawElement() override;
    void InitElement() override {};
    void UpdateElement() override {};
};