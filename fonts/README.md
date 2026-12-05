# Bundled fonts

Fonts embedded in the application (Qt resources) and registered at startup by `Theme::initialize()`
(`phon/gui/theme/theme.cpp`). All are under the SIL Open Font License 1.1; see the `*-OFL.txt` files.

| Family | Files | Use | Source |
|---|---|---|---|
| Inter 4.1 | `Inter-Regular/Medium/SemiBold.ttf` | interface text | <https://github.com/rsms/inter/releases/tag/v4.1> (`extras/ttf`) |
| JetBrains Mono NL 2.304 | `JetBrainsMonoNL-Regular/Medium.ttf` | numbers, readouts, console, default script font | <https://github.com/JetBrains/JetBrainsMono/releases/tag/v2.304> (no-ligature variant, so `!=` or `->` stay as typed) |
| Noto Sans | `NotoSans-Regular/SemiBold.ttf` | IPA transcriptions (fallback after installed SIL fonts) | Noto project, <https://github.com/notofonts/latin-greek-cyrillic> |
