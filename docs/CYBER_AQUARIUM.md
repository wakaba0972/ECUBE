# Cyber Aquarium ecosystem (v0.96)

Native C++ strip renderer, no full-screen framebuffer. Existing IMU fusion, feeding/growth and collapse/recovery remain. New bounded glyph capacity: 160 live and 160 snapshot glyphs (previously 64 each). All new state is scene-local and reset on re-entry; no NVS changes.

- Sparse ASCII caustics, rays, floating plankton and moving body illumination.
- Hunger, fatigue, joy, curiosity and fear influence eye glyphs and swimming. Strong roll causes fear; sleep is interrupted by hunger.
- Damped current driven by roll rate affects plants, bubbles, food and swimming. No full fluid solver.
- Six independently scheduled events, serialized to avoid clutter: jellyfish (180–300s), schooling fish (120–240s), vent (60–120s), bloom (300–600s), leviathan (900–1800s), ghost (1200–2400s). Timings are active simulation seconds, not wall-clock guarantees.
- Deep-sea glow transitions over ~4.3s; 25–45s glow episodes, initially after 180s, then 180–360s intervals. Bloom and mutation also affect glow.
- Three plants grow, branch and shed leaves; roots stay anchored to screen.
- Golden food (2% of spawn attempts) or rare ordinary meal mutation (2%) temporarily produces a double-tail, deep-sea or ghost variant for 45–90s. Visual mutations preserve the seven-glyph feeding collision model; no permanent genetic inheritance.

`python scripts/test_aquarium.py` exercises real update and rendering code with host stubs. `ECUBE_SANITIZE=1` enables ASan/UBSan. Hardware FPS, free heap, IMU sign and flash size need physical/CI validation.
