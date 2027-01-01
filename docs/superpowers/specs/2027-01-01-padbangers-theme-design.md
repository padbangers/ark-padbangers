# UI theme "Padbangers"

**Why.** A look of its own with a narrow, readable font, strong contrast and red as the lead colour, in the manner of today's DAWs.

**What.** Design S1 "Studio" as one more entry of UI Theme. Keys, menus and functions stay as they are. Name of a parameter large; its value takes its place while it is turned
or clicked (name and value side by side were tried first: too small and often cut). No text smaller than in the other themes.
Selected = red frame, playing = green, P-lock = yellow, modulation = orange. Page dots: white and filled, the active one is elongated.

**Approaches.**
1. Only new colours in `uiThemes[]`: smallest, but the font and the shapes stay.
2. A flag `uiPad` with its own branches in the existing drawing functions: new shapes, and the other themes stay pixel for pixel as they were. **Chosen.**
3. A second set of screens: cleanest code, but each later function would have to be drawn twice.

**Checks.** Themes 0-5 drawn by the real firmware in the emulator and compared pixel by pixel with the version before. RAM1 code stays below 327,680 bytes.

**Device selection** (approved the same day, all themes): tiles, a tab per category, FAVORITES first, alphabetical. Left encoders choose and
load, right encoders change the tab and mark favorites. Not chosen: two lists side by side (group left, device right). No Device and No FX
become Delete Device and Delete FX in DEVICE CONFIG.
