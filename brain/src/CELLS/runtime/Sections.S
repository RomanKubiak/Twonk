/* A cell's panel, carried in its program file (scripture/brain/cells.md, "Panels"):
 *   .twonk.ui   a ctrlr6 panel as JSON (CELL_UI_JSON names the file)
 *   .twonk.lua  its Lua (CELL_UI_LUA; before it CELL_UI_LUA_LIB, drawing functions shared by panels,
 *               CELL_UI_LUA_RACK, the rack strips' functions, and CELL_UI_LUA_DATA, a table of
 *               presets, say: all one chunk)
 *   .twonk.presets  its presets as text (CELL_PRESETS): "preset NAME", then "id value" lines
 * Sections that are not loaded: the core reads them from the file, the cell never maps them.
 * A cell with neither gets a panel the core draws from its parameters' widget types. */
#ifdef CELL_UI_JSON
    .section .twonk.ui,"",%progbits
    .incbin CELL_UI_JSON
#endif
#ifdef CELL_UI_LUA
    .section .twonk.lua,"",%progbits
#ifdef CELL_UI_LUA_LIB
    .incbin CELL_UI_LUA_LIB
#endif
#ifdef CELL_UI_LUA_RACK
    .incbin CELL_UI_LUA_RACK
#endif
#ifdef CELL_UI_LUA_DATA
    .incbin CELL_UI_LUA_DATA
#endif
    .incbin CELL_UI_LUA
#endif
#ifdef CELL_PRESETS
    .section .twonk.presets,"",%progbits
    .incbin CELL_PRESETS
#endif
    .section .note.GNU-stack,"",%progbits
