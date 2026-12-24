# Frost on a chilled player's screen (2026-12-22)

Short design; approved in conversation 2026-12-22 ("Ok implement the effect").

**Intent.** When the Freeze Ray chills you, your own screen frosts over at the edges, so you feel the Chill and not just see a
bar over your head. Only the chilled player sees it.

**Approaches considered.**
1. Post-process frost material on your own camera: edges pale blue, blurred and warped like iced glass, crystal-broken inner
   edge. Most like real ice; most work. **Picked by the user.**
2. A painted frost image on the HUD (Astra), faded and scaled in. Quick, but flat: no blur, reads like a sticker.
3. Stronger HUD bands with a jagged edge. Cheapest, least like ice.

**What you see.**
- Frost creeps in from the edges as Chill builds; at full Chill it reaches about a third of the way to the centre. The centre is
  always clear for aiming.
- Thaws as Chill drains; gone instantly on death (death already clears Chill).
- The crystal pattern drifts very slowly; Reduce motion holds it still.
- Other players still see only the blue Chill bar over the target.
- Replaces the faint HUD bands (`APressureHUD::DrawFrostEdge`), which are removed.

**Constraints.** Unchilled players pay nothing (blendable weight 0). Never on a dedicated server or another player's camera.
Chill arrives in replicated 2.5 steps, so the shown amount is smoothed on the client.

**Left to the builder.** Exact colours, blur taps, noise scale; the material is made by a script like `make_tracer_material.py`.
