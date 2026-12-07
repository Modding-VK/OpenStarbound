-- Extra7 E7-K + Extra5 DualSense map (opt A):
-- topTabs Keyboard | Controller; Controller nests padTabs Map | Binds.
-- Map = Halo-style DualSense canvas · Binds = BindingsMenu gamepad host.
-- DenseUint32 OFF · DualSense-only first tip.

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
  -- Nested Map|Binds bar under Controller.
  local padBar = 16
  local padInnerH = math.max(innerH - padBar, 64)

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
          padTabs = {
            type = "tabSet",
            tabButtonBaseImage = categories.tabButtonBaseImage,
            tabButtonHoverImage = categories.tabButtonHoverImage,
            tabButtonBaseImageSelected = categories.tabButtonBaseImageSelected,
            tabButtonHoverImageSelected = categories.tabButtonHoverImageSelected,
            tabButtonPressedOffset = categories.tabButtonPressedOffset or {0, 0},
            tabButtonTextOffset = categories.tabButtonTextOffset or {0, -1},
            tabButtonSpacing = categories.tabButtonSpacing or {-1, 0},
            rect = {0, 0, w, innerH},
            tabs = {
              {
                tabName = "map",
                tabTitle = "Map",
                children = {
                  mapCanvas = {
                    type = "canvas",
                    rect = {0, 0, w, padInnerH},
                    captureMouseEvents = false
                  }
                }
              },
              {
                tabName = "binds",
                tabTitle = "Binds",
                children = {
                  controllerHost = {
                    type = "widget",
                    rect = {0, 0, w, padInnerH}
                  }
                }
              }
            }
          }
        }
      }
    }
  }

  return config
end
