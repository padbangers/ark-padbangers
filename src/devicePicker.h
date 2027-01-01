#ifndef DEVICE_PICKER_H
#define DEVICE_PICKER_H
// Padbangers: SELECT DEVICE and SELECT FX. One tab per category with a tile per device, tabs and tiles in alphabetical order, and FAVORITES first.
// Left encoders: turn = tile (past the last one, on to the next tab), click = load (listAction). Right encoders: turn = tab, click = favorite.
// uiSelect stays the position in deviceList / devFxList, as before; 0 (No Device / No FX) has no tile: no favorites yet, nothing selected.
// Removing them: DEVICE CONFIG > Delete Device, Delete FX.

// In the EEPROM the bits are inverted: never written (0xFF) = no favorites. One bit per device number: the official ones from bit 0 up,
// the own ones (250, 249...) from bit 63 down.
const uint32_t PICK_DEV_ADDRESS = 272;   // 8 bytes
const uint32_t PICK_FX_ADDRESS = 280;    // 4 bytes
static_assert(OFFICIAL_DEVICES + OWN_DEVICES <= 64 && MAX_DEV_FX_2 <= 32, "favorites: no bits left");

uint8_t pickTab = 0;                     // 0 = FAVORITES

static inline bool pickFx() { return selMenu == DEVICE_FX_ADD; }
bool pickOpen() { return specialUi && !clusterMode && (selMenu == DEVICE_ADD || selMenu == DEVICE_FX_ADD); }
static inline uint8_t pickTabs(bool fx) { return fx ? 1 + CAT_SPACE - CAT_COLOR + 1 : 1 + CAT_SYNTH - CAT_CV + 1; }

FLASHMEM static uint8_t pickCat(bool fx, uint8_t i) { return fx ? fxMeta(devFxList[i]).cat : deviceMeta(deviceList[i]).cat; }
FLASHMEM static uint8_t pickTabOf(bool fx, uint8_t i) { return i == 0 ? 0 : 1 + pickCat(fx, i) - (fx ? CAT_COLOR : CAT_CV); }
FLASHMEM static const char* pickName(bool fx, uint8_t i) { return fx ? devFxNameLowercase[devFxList[i]] : deviceNameLowercase[deviceRow(deviceList[i])]; }

FLASHMEM static uint8_t pickBit(bool fx, uint8_t i)
{
    if(fx) return devFxList[i];
    const uint8_t dev = deviceList[i];
    return dev < OFFICIAL_DEVICES ? dev : 63 - (FIRST_OWN_DEVICE - dev);
}

FLASHMEM static uint64_t pickFavorites(bool fx)
{
    uint64_t bits = 0;
    for(uint8_t b = 0; b < (fx ? 4 : 8); b++)
        bits |= (uint64_t)(uint8_t)~EEPROM.read((fx ? PICK_FX_ADDRESS : PICK_DEV_ADDRESS) + b) << (8 * b);
    return bits;
}

// capitals do not count: FoMo before Harm Osc
FLASHMEM static bool pickBefore(const char* a, const char* b)
{
    while(*a && (*a | 0x20) == (*b | 0x20)) { a++; b++; }
    return (*a | 0x20) < (*b | 0x20);
}

// the positions in the list of the tiles of a tab, sorted by name
FLASHMEM static uint8_t pickTiles(bool fx, uint8_t tab, uint64_t favorites, uint8_t* tiles)
{
    uint8_t n = 0;
    for(uint8_t i = 1; i < (fx ? MAX_DEV_FX : MAX_DEVICES); i++)
    {
        if(tab == 0 ? !(favorites >> pickBit(fx, i) & 1) : pickTabOf(fx, i) != tab) continue;
        const char* name = pickName(fx, i);
        uint8_t k = n++;
        for(; k > 0 && pickBefore(name, pickName(fx, tiles[k - 1])); k--) tiles[k] = tiles[k - 1];
        tiles[k] = i;
    }
    return n;
}

FLASHMEM static int8_t pickFind(const uint8_t* tiles, uint8_t n)
{
    for(uint8_t k = 0; k < n; k++) if(tiles[k] == uiSelect) return k;
    return -1;
}

FLASHMEM static void pickGoTab(bool fx, uint8_t tab, bool last)
{
    uint8_t tiles[MAX_DEVICES];
    const uint8_t n = pickTiles(fx, tab, pickFavorites(fx), tiles);
    pickTab = tab;
    uiSelect = n == 0 ? 0 : tiles[last ? n - 1 : 0];
}

// from makeItSpecial(), with uiSelect on what the track has: its tab. Nothing there: FAVORITES, or the first category without favorites
FLASHMEM void pickEnter(bool fx)
{
    if(uiSelect != 0 && uiSelect < (fx ? MAX_DEV_FX : MAX_DEVICES)) pickTab = pickTabOf(fx, uiSelect);
    else pickGoTab(fx, pickFavorites(fx) != 0 ? 0 : 1, false);
}

FLASHMEM static void pickTurn(bool fx, int8_t amount)
{
    const int8_t dir = amount < 0 ? -1 : 1;
    const uint64_t favorites = pickFavorites(fx);
    uint8_t tiles[MAX_DEVICES];
    uint8_t n = pickTiles(fx, pickTab, favorites, tiles);
    int8_t k = pickFind(tiles, n);
    for(; amount != 0; amount -= dir)
    {
        if(k + dir >= 0 && k + dir < n) k += dir;
        else
        {
            const int8_t tab = pickTab + dir;
            if(tab < 0 || tab >= pickTabs(fx) || (tab == 0 && favorites == 0)) break;
            pickTab = tab;
            n = pickTiles(fx, tab, favorites, tiles);
            k = dir > 0 ? 0 : n - 1;
        }
    }
    uiSelect = k >= 0 && k < n ? tiles[k] : 0;
}

FLASHMEM static void pickStar(bool fx)
{
    if(uiSelect == 0) return;
    uint8_t tiles[MAX_DEVICES];
    const int8_t k = pickFind(tiles, pickTiles(fx, pickTab, pickFavorites(fx), tiles));
    const uint8_t bit = pickBit(fx, uiSelect);
    const uint32_t address = (fx ? PICK_FX_ADDRESS : PICK_DEV_ADDRESS) + bit / 8;
    EEPROM.write(address, EEPROM.read(address) ^ (1 << (bit % 8)));
    if(pickTab != 0) return;
    // in FAVORITES its tile is gone: the cursor goes to the one in its place
    const uint8_t n = pickTiles(fx, 0, pickFavorites(fx), tiles);
    uiSelect = n == 0 ? 0 : tiles[constrain(k, 0, n - 1)];
}

// from processUI(): the core encoders in these lists. true: done. The click of the left ones loads, in listAction()
FLASHMEM bool pickInput(uint8_t id, bool isEncoder, bool state, int8_t amount)
{
    if(!pickOpen() || id < ENC_CORE_4 || id > ENC_SELECT) return false;
    const bool fx = pickFx();
    const bool right = id == ENC_VALUE || id == ENC_CORE_4;
    if(!isEncoder)
    {
        if(!right) return uiSelect == 0;   // nothing selected: nothing to load
        if(state && !buttonRef[BUTT_SHIFT]) pickStar(fx);
    }
    else if(right) pickGoTab(fx, constrain(pickTab + (amount < 0 ? -1 : 1), 0, pickTabs(fx) - 1), false);
    else pickTurn(fx, amount);
    return true;
}

// header: track, tab and a dot per tab
FLASHMEM void pickHeader()
{
    PROGMEM static const char names[11][10] = {"FAVORITES", "CV", "DRUM", "MIDI", "OSC", "PHYSICAL", "SAMPLE", "SYNTH", "COLOR", "DYNAMICS", "SPACE"};
    const bool fx = pickFx();
    char box[6];
    headerFirstCell();
    tft.setFont(HEADER_FONT);
    if(masterSelect) strcpy(box, "MST");
    else sprintf(box, "T%02d", selTrack + 1);
    if(uiPad) tft.setCursor((30 - tft.strPixelLen(box)) / 2, HEADER_TEXT_Y - 6);
    else tft.setCursor(20, HEADER_TEXT_Y, true);
    tft.print(box);
    if(!uiPad) tft.setFont(Arial_8_Bold);
    else if(pickTab == 0 && !fx) tft.setFont(Roboto_10_Bold);   // the longest one, next to the most dots
    tft.setCursor(uiPad ? 34 : 43, HEADER_TEXT_Y - (uiPad && (pickTab != 0 || fx) ? 6 : 4));
    if(fx) tft.print("FX ");   // the other slot of the track
    tft.print(names[pickTab == 0 || !fx ? pickTab : pickTab + 7]);

    const uint8_t tabs = pickTabs(fx);
    const int16_t dot = uiPad ? 4 : 3, gap = 2, active = uiPad ? 11 : 8;
    int16_t x = 157 - active - (tabs - 1) * (dot + gap);
    for(uint8_t i = 0; i < tabs; i++)
    {
        const int16_t w = i == pickTab ? active : dot;
        tft.fillRect(x + 1, 6, w - 2, dot, UiHeaderText);
        tft.fillRect(x, 7, w, dot - 2, UiHeaderText);
        x += w + gap;
    }
}

FLASHMEM void printSelectDevice(bool fx)
{
    const int16_t TOP = 18, TILE_H = 20, PITCH = 22, BAR_Y = 107;
    const uint8_t COLS = 3, ROWS = 4;
    const uint64_t favorites = pickFavorites(fx);
    const uint8_t current = fx ? chan[selTrack].devFx : chan[selTrack].device;
    uint8_t tiles[MAX_DEVICES];
    const uint8_t n = pickTiles(fx, pickTab, favorites, tiles);

    if(n == 0)
    {
        tft.setFont(Arial_10);
        tft.setTextColor(LightGrey);
        tft.setCursor(80, 50, true);
        tft.print("No favorites yet");
        tft.setFont(Arial_8);
        tft.setCursor(80, 70, true);
        tft.print("Click the right encoder");
        tft.setCursor(80, 82, true);
        tft.print("on a tile to add it");
        return;
    }

    // more than 12: the rows scroll, with a bar on the right
    const int8_t rows = (n + COLS - 1) / COLS;
    const bool scroll = rows > ROWS;
    const int8_t first = scroll ? constrain(pickFind(tiles, n) / COLS - 1, 0, rows - ROWS) : 0;
    const int16_t w = scroll ? 51 : 52;
    for(uint8_t k = first * COLS; k < n && k < (first + ROWS) * COLS; k++)
    {
        const uint8_t i = tiles[k];
        const bool selected = i == uiSelect;
        const int16_t x = (k % COLS) * (w + 2);
        const int16_t y = TOP + (k / COLS - first) * PITCH;
        tft.fillRect(x, y, w, TILE_H, selected ? menuRowColor(true) : UiCell);
        if(selected && !uiPad) tft.drawRect(x, y, w, TILE_H, Orange);
        const char* name = pickName(fx, i);
        tft.setFont(uiPad && selected ? Roboto_9_Bold : Arial_8);
        if(uiPad && tft.strPixelLen(name) > w - 2) tft.setFont(selected ? Roboto_8_Bold : Roboto_8);
        const uint16_t color = selected ? (uiPad ? White : Orange) : current == (fx ? devFxList[i] : deviceList[i]) ? playColor() : White;
        tft.setTextColor(color);
        tft.setCursor(x + (w - tft.strPixelLen(name) + 1) / 2, y + 7);
        tft.print(name);
        if(favorites >> pickBit(fx, i) & 1)
        {
            tft.setFont(uiPad ? Roboto_11_Bold : Arial_10_Bold);
            tft.setTextColor(selected ? color : UiHighlight);
            tft.setCursor(x + w - tft.strPixelLen("*"), y + 1);
            tft.print("*");
        }
    }
    if(scroll)
    {
        const int16_t h = ROWS * PITCH - 2;
        tft.fillRect(158, TOP, 2, h, UiTrack);
        tft.fillRect(158, TOP + first * h / rows, 2, ROWS * h / rows, UiLight);
    }

    // what the selected one costs (deviceMeta, fxMeta), and POLY and STEREO
    const DeviceMeta m = fx ? fxMeta(devFxList[uiSelect]) : deviceMeta(deviceList[uiSelect]);
    tft.fillRect(0, BAR_Y, 160, 19, UiCell);
    tft.setFont(Arial_8);
    tft.setTextColor(LightGrey);
    const char* const labels[2] = {"CPU", "RAM"};
    const uint8_t levels[2] = {m.cpu, m.ram};
    for(uint8_t r = 0; r < 2; r++)
    {
        if(levels[r] == META_NO_DATA) continue;
        const int16_t x = 4 + r * 46;
        tft.setCursor(x, BAR_Y + 6);
        tft.print(labels[r]);
        const int16_t bx = x + tft.strPixelLen(labels[r]) + 2;
        for(uint8_t i = 0; i < 3; i++) tft.fillRect(bx + i * 6, BAR_Y + 7, 5, 6, i < levels[r] ? UiLight : DarkerGrey);
    }
    const bool poly = m.caps & IS_CHORDS, stereo = m.caps & IS_STEREO;
    const char* kind = stereo && (m.caps & MONO_TO_STEREO) ? "MONO>ST" : poly && stereo ? "POLY ST" : poly ? "POLY" : stereo ? "STEREO"
        : m.cat == CAT_CV || m.cat == CAT_MIDI ? "" : "MONO";
    tft.setCursor(157 - tft.strPixelLen(kind), BAR_Y + 6);
    tft.print(kind);
}

#endif
