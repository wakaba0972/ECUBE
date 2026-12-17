# Cyber Aquarium ecosystem (v0.99)

Native C++ strip renderer, no full-screen framebuffer. Existing IMU fusion, feeding/growth and collapse/recovery remain. New bounded glyph capacity: 160 live and 160 snapshot glyphs (previously 64 each). All new state is scene-local and reset on re-entry; no NVS changes.

- Sparse ASCII caustics, rays, floating plankton and moving body illumination.
- Hunger, fatigue, joy, curiosity and fear influence eye glyphs and swimming. Strong roll causes fear; sleep is interrupted by hunger.
- Damped current driven by roll rate affects plants, bubbles, food and swimming. No full fluid solver.
- Four independently scheduled events, serialized to avoid clutter: jellyfish (180–300s), schooling fish (120–240s), vent (60–120s), bloom (300–600s). Timings are active simulation seconds, not wall-clock guarantees.
- Deep-sea glow transitions over ~4.3s; 25–45s glow episodes, initially after 180s, then 180–360s intervals. Bloom and mutation also affect glow.
- Three plants grow, branch and shed leaves; roots stay anchored to screen.
- Golden food (2% of spawn attempts) or rare ordinary meal mutation (2%) temporarily produces a double-tail or deep-sea variant for 45–90s. Visual mutations preserve the seven-glyph feeding collision model; no permanent genetic inheritance.

`python scripts/test_aquarium.py` exercises real update and rendering code with host stubs. `ECUBE_SANITIZE=1` enables ASan/UBSan. Hardware FPS, free heap, IMU sign and flash size need physical/CI validation.

Scared and happy fish keep the normal o eye and display ! or ^^ beside the reaction label. Vent bubbles emerge separately and leave the top; schools leave the screen completely; bloom fades in and out.

 v1.3: Pink spotted jellyfish with a contracting bell, scalloped rim, four phase-lagged trailing tentacles and pulse-driven horizontal swimming. The 17-second event enters and exits fully off-screen; event frequency unchanged.

- v1.4: Approved minimalist jellyfish preview: 12 glyphs, one rotated parenthesis dome, three scalloped rim glyphs and eight trailing tentacle glyphs. No interior spots. Motion and event timing unchanged.
