# Fluxie

A sidelit desk light with a clock and weather display.

## use

- On first use, Wi-Fi setup appears automatically. After connection, the clock syncs and opens.
- Turn from the clock to open the menu. Press opens the menu, or resumes setup if the clock is unset. Back toggles the light.
- Turn to browse or adjust. Press to select or finish. Back returns. The main menu remembers the last selected destination, including after a restart. It tracks around a circle of destinations, with each label attached to a spoke. Selecting a destination slides into its screen; submenu cursors slide vertically and weather pages slide horizontally.
- Weather has current conditions, 24-hour temperature and precipitation graphs, and a seven-day strip of icons and high/low temperatures. Turn right through weather, temperature, precipitation, then the forecast. Each encoder click selects one day with a smooth slide. Turn left before today to return to precipitation; Back returns to the weather overview, then the main menu. Press to refresh.
- The Display wheel item contains contrast, timeout, and the clock text and node border. Timeout ranges from 30 seconds to 60 minutes, then Unlimited; Unlimited requires confirmation and warns about OLED burn-in. Settings contains units, weather ZIP code, Wi-Fi details, and factory reset. Connect shows WLED and network details; turn to scroll. Press a clock-hand setting to change it.
- Help covers controls, each main menu, and setup. Turn to scroll each topic.
- Timezone lists names and offsets in GMT order and skips unused fractional offsets. New setups default to Eastern (GMT-05:00). Changes apply immediately and save after a short pause; daylight-saving changes are manual.
- ZIP edits save after the fifth digit or when you press Back.
- The Clock wheel item contains time and date formats, timezone, clock sync, hand settings, and a view that can follow the hour, minute, or second hand. Follow distance selects a point from the center (0%) to the tip (100%); the default is 65%, following the second hand. Date formats are Jan. 24 (default) and 01/24. Weather defaults to Fahrenheit, inches, and mph; saved choices take precedence.
- Panes lets you choose each pane's weather condition and RGB color. Pane 1 is at the bottom/front. The defaults are sun, partly cloudy, cloudy, cloudy night, night, rain, thunder, snow, drizzle, and freezing rain; additional choices are fog, wind (at least 30 km/h), AQI (US AQI 101+), and severe weather (WMO codes 95-99). AQI comes from Open-Meteo's air-quality API. In WLED, open Settings > Usermods > Fluxie for the same settings and color pickers. Multiple matching panes all light up. Weather mode stays dark until a valid forecast arrives and retains the last forecast during a connection failure.
- Light has brightness and Solid, Weather, and Demo modes. New setups default to Visual brightness at 100%; press to switch to Standard, or Back to return. Visual evens out perceived brightness in Fluxie effects using estimated WS2812E output. It can make white much dimmer, and may need adjustment for your LEDs and diffuser. Other WLED patterns only use the selected brightness steps.
- Solid fills the panes with its own color. In either RGB editor, turn to change the underlined digit and press for the next; Back saves. Demo fades between panes at the selected blend speed. Extras offers a WLED pattern list and a Keep setup AP on toggle. Apply Fluxie effects to a segment containing all 40 LEDs.
- Under Light > Mode > Weather, select the effect and toggle blending of related conditions and simultaneous statuses. New setups default to Weather with Color roll and blending on. Blend speed ranges from 1 to 10. The same settings are available in WLED. Blends crossfade through every applicable assigned pane, including the current weather condition and matching fog, wind, AQI, or severe weather statuses. Effects are Steady, Breathe, Wave, and Color roll. Color roll uses a fixed rainbow blended with the pane color.
- Existing five-group weather colors are replaced by per-pane defaults when upgrading. Set individual pane colors again if you customized them. The previous Fluxie mode choice is retained.
- Network reset clears Wi-Fi credentials and static IP settings, then restarts in setup mode. It keeps the AP name and password. Factory reset clears settings, Wi-Fi, and presets. It opens on Cancel and requires confirmation.

The startup splash appears before the analog clock. Digital time stays centered over its hands in all home clock views; the same clock forms the center of the menu wheel. The ZIP editor uses larger digits. Menus return to the clock when idle; any input wakes a sleeping display.

## style

The aim is quiet, useful, easy to understand, and fun, in both the device and its code.

- Prefer plain, direct code that a person can follow and rewrite.
- Keep features small and controls consistent. Add structure only when it helps readability.
- Use restrained English labels, consistent text sizes, and uncluttered screens. Skip routine navigation tooltips.
- Keep comments short, mostly lowercase, and focused on intent. Explain each drawn screen simply; skip comments that repeat the code.

## input

On ESP32, a separate input task samples the expander and queues up to 128 clicks/button presses while the UI is busy. The main loop applies them in order. I2C reads share ESP-IDF's transaction lock with the display, using a fixed bus clock. If the task cannot start, input falls back to loop polling.

`Fluxie Input queue drops` in `/json/info` counts queue overflow, not missed electrical transitions. Long interrupt-disabled stalls or a blocked I2C bus can still lose transitions; the PCF8574 does not count encoder steps in hardware.

## display and animation

The SSD1306 uses a full 128x64 U8g2 framebuffer on the shared I2C bus. The existing bus clock is 400 kHz; the PCF8574 is specified for 100 kHz, so verify the installed part and wiring before relying on this setting. Display transfers are synchronous and can block the input sampler on the shared bus. No physical timing measurements are available from this workspace. At 400 kHz, 1024 bytes plus ACK bits require about 23 ms; protocol overhead adds time. The display skips unchanged frames and transfers changed 8x8 tile spans, falling back to a full frame when most tiles change. Animation frames are scheduled about 33 ms apart from start to start; transfers remain synchronous. The orbital animation uses elapsed time and retargets without a queue. Submenus and weather retain their existing animations. Benchmark input loss, transfer duration, and LED output on the actual hardware.

## responsiveness

On ESP32, weather networking and parsing run in a separate task. The UI reads complete snapshots without waiting; results for an old location are discarded. Failed requests keep the last forecast and wait a minute before retrying. If the worker cannot start, local controls still work.

Settings save after 750 ms without another settings change. OLED transfers use a short bus timeout and skip an unreachable display for a second before retrying. WLED's own networking and filesystem work can still pause its main loop.

## code

- `usermod_fluxie.h`: WLED lifecycle and saved config.
- `hardware/`: wiring, display, encoder, and buttons.
- `ui/`: state, menu, input, and actions. `fluxie_ui_render.h` draws the clock and menus; `fluxie_ui_weather.h` draws weather screens and transitions.
- `weather/`: saved forecast, worker queues, Open-Meteo requests, and parsing.
- `assets/`: weather icons and startup splash.

## build

The local `esp32c3dev_fluxie` override supplies the ESP32-C3 build, I2C pins, and display dependency. Wiring constants live in `hardware/fluxie_config.h`.
Fluxie builds use shorter USB serial startup waits so the splash appears sooner when no serial monitor is connected. A monitor that opens late may miss early startup messages.

```sh
npm ci
npm run build
npm test
pio run -e esp32c3dev_fluxie
```
