-- Offline tests for the Retail Browser. Not in RetailBrowser.toc, so the game never loads them. From the addon folder:
--   "C:\Program Files (x86)\Lua\5.1\lua.exe" Tests/run.lua

package.path = "./?.lua;./Tests/?.lua;" .. package.path

local h = require("harness")
require("mock_wow").install()

dofile("Core.lua")
dofile("Theme.lua")
dofile("Art.lua")
dofile("Layout.lua")
dofile("Commands.lua")
dofile("Overview.lua")
dofile("BuildModel.lua")
dofile("ItemShapes.lua")
dofile("RowText.lua")
dofile("FilterModel.lua")
dofile("Columns.lua")
dofile("BulkActions.lua")
dofile("InspectorData.lua")
dofile("ActionModel.lua")
dofile("Tips.lua")

require("test_theme")
require("test_art")
require("test_layout")
require("test_overview")
require("test_no_scale")
require("test_buttons")
require("test_header")
require("test_build_model")
require("test_item_shapes")
require("test_asset_problem")
require("test_row_text")
require("test_filters")
require("test_bulk")
require("test_inspector")
require("test_actions")
require("test_copy")
require("test_tips")

os.exit(h.run())
