#pragma once

/*
============================================================================
 EE-1176 faceplate — one baked bitmap holds the panel, the knob bodies, the
 keys at rest, the meter dial and every printed legend. The only thing drawn
 here in code is the revision badge, because it follows a parameter.
============================================================================
*/

#include "ui/DesignSystem.h"

namespace eon {
namespace ds {

class FaceplateControl : public IControl
{
public:
  FaceplateControl(const IRECT& bounds, const IBitmap& panel, int revisionParamIdx)
  : IControl(bounds, revisionParamIdx), mPanel(panel)
  {
    mIgnoreMouse = true;
  }

  void OnRescale() override { mPanel = GetUI()->GetScaledBitmap(mPanel); }

  void Draw(IGraphics& g) override
  {
    g.DrawBitmap(mPanel, mRECT, 0, 0);

    const bool revA = GetValue() >= 0.5;
    const float x = gen::kRevBadge.x;
    const float y = gen::kRevBadge.y;
    g.FillCircle(ToIColor(revA ? gen::kRevA : gen::kAccent), x - 17.f, y, 3.f);
    g.DrawText(IText(gen::kTypeCaption, ToIColor(gen::kTextDim), type::kPanelBold, EAlign::Near, EVAlign::Middle),
               revA ? "REV A" : "REV E", IRECT(x - 10.f, y - 8.f, x + 30.f, y + 8.f));
  }

private:
  IBitmap mPanel;
};

} // namespace ds
} // namespace eon
