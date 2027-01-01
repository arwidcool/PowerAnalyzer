# Third-party parts

The [MIT License](LICENSE) covers the hardware, firmware, app and documents of PowerAnalyzer. These parts keep their own licence:

| Part | Where | Licence |
|---|---|---|
| WCH example code and headers | `firmware/evt-dualcore` | Copyright Nanjing Qinheng Microelectronics, for use with its microcontrollers |
| Linker scripts, based on the ones of WCH and PlatformIO | `firmware/main-h417/ldscripts` | As their originals |
| Barlow | `app/ui/src/assets/fonts`, `firmware/main-h417` | SIL Open Font License 1.1, text beside the fonts |
| JetBrains Mono | the same folders | SIL Open Font License 1.1, text beside the fonts |
| EasyEDA and EasyEDA Spark logos | `docs/readme/brand` | Property of EasyEDA |

Libraries that a build downloads, such as the WCH chip library and the Rust and npm packages, come under their own licences. The web app carries the texts of its packages and fonts, and of the WCH chip library and newlib in the firmware: **Help > About PowerAnalyzer > Licences**, file `LICENSES.TXT` on the card.
