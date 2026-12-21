#pragma once
#include <libultraship/libultraship.h>

namespace GameUI {
    void SetupGuiElements();
    void Destroy();
    void CloseMenuBar(); // @vrcoop: closes the F1 menu the way its toggle (F1, or the stick click in VR) does
}

class GameMenuBar : public Ship::GuiMenuBar {
  public:
    using Ship::GuiMenuBar::GuiMenuBar;
  protected:
    void DrawElement() override;
    void InitElement() override {};
    void UpdateElement() override {};
};