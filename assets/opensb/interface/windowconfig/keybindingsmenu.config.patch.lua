-- Extra7 E7-K: wrap Game Binds with topTabs Keyboard | Controller.
-- Preserves packed player/toolbar/game sub-tabs under Keyboard.
-- Controller hosts a compact BindingsMenu (see StarKeybindingsMenu).

function patch(config)
  local layout = config.paneLayout
  if not layout or not layout.categories then
    return config
  end

  layout.panefeature = layout.panefeature or {}
  layout.panefeature.positionLocked = false

  local categories = layout.categories
  local catRect = categories.rect or {13, 29, 203, 205}
  local w = catRect[3] - catRect[1]
  local h = catRect[4] - catRect[2]
  -- Reserve vertical space for the new top tab bar inside the same chrome.
  local topBar = 18
  local innerH = math.max(h - topBar, 80)

  categories.rect = {0, 0, w, innerH}

  layout.categories = nil
  layout.topTabs = {
    type = "tabSet",
    tabButtonBaseImage = categories.tabButtonBaseImage,
    tabButtonHoverImage = categories.tabButtonHoverImage,
    tabButtonBaseImageSelected = categories.tabButtonBaseImageSelected,
    tabButtonHoverImageSelected = categories.tabButtonHoverImageSelected,
    tabButtonPressedOffset = categories.tabButtonPressedOffset or {0, 0},
    tabButtonTextOffset = categories.tabButtonTextOffset or {0, -1},
    tabButtonSpacing = categories.tabButtonSpacing or {-1, 0},
    rect = catRect,
    zlevel = categories.zlevel or 9,
    tabs = {
      {
        tabName = "keyboard",
        tabTitle = "Keyboard",
        children = {
          categories = categories
        }
      },
      {
        tabName = "controller",
        tabTitle = "Controller",
        children = {
          controllerHost = {
            type = "widget",
            rect = {0, 0, w, innerH}
          }
        }
      }
    }
  }

  return config
end
