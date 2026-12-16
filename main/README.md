# Device composition root

ESP-IDF invokes app_main once. It initializes NVS and ESP-Iris, retains Vibe Mode access,
then starts app_play. Display, game and audio resources are owned until reboot. The
renderer accepts the application after completing its first physical frame.
Component pins are in idf_component.yml. The original Snap Lab resources are still
packaged for compatibility with the existing partition layout.

See the [application guide](../README.md) for simulator, build and installation steps.
