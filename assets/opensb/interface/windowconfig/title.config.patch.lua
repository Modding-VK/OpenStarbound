function patch(data)
  for i, v in pairs(data.mainMenuButtons) do
    if not v.rightAnchored then
      v.offset[2] = v.offset[2] + (v.key == "quit" and -5 or 15)
    end
  end
  data.skyBackdropDarken = jarray{0, 0, 0, 64}

  -- opensbOverwriteTitleLogo (default true): OSB starbound/easter-egg logo.
  -- false: vanilla/FU path — firstlogo.png (mods like FrackinUniverse override it).
  local overwrite = assets.getConfiguration("opensbOverwriteTitleLogo")
  if overwrite == false then
    data.backdropImages = jarray{
      jarray{jarray{0, -30}, "/interface/title/blackbar.png", 0.5},
      jarray{jarray{0, 10}, "/interface/title/firstlogo.png", 0.5}
    }
  else
    local rng = sb.makeRandomSource(os.time())
    local barst = rng:randUInt(3000) == 0 and "barst"
    local terry = barst and rng:randUInt(5) == 0 and "starraria.png"
    local logo = terry or ((barst or "starb") .. "ound.png")
    data.backdropImages = jarray{
      jarray{
        jarray{0, 0},
        "/interface/title/" .. logo,
        terry and 0.75 or 0.5,
        jarray{0.5, terry and 0.75 or 0.5},
        { terry = terry }
      }
    }
  end

  data.scripts = jarray{"/interface/title/title.lua"}
  return data
end
