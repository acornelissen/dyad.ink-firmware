# Firmware guides

**Rev A only.** [Download the latest firmware](https://github.com/acornelissen/dyad.ink-firmware/releases/latest) · [Update by microSD](../README.md#updates) · [Check your board revision](https://github.com/acornelissen/dyad.ink/tree/main/hardware)

## Using dyad.ink

- [Two-panel reading](../README.md#two-panels) and the [cover display](../README.md#the-cover-display)
- [Word notes](dyadink-word-notes.md) and [dictionary files](dictionary.md)
- [Literary clock](dyadink-literary-clock.md) and [custom fonts](sd-card-fonts.md)
- [File formats](file-formats.md) and [web transfers](webserver.md)

## Working on the firmware

- [Source layout](../README.md#repository-layout) and [build requirements](../README.md#building). Building requires the private SDK.
- [ULP and deep sleep build notes](dyadink-ulp-build.md) and [flash usage for 0.2.0](dyadink-flash-assets.md)
- [Bench commands](../README.md#the-bench), [tests](../test/) and [licences](../licenses/)

## CrossPoint references

The [original user guide](../USER_GUIDE.md) and [project overview](crosspoint-readme.md) cover several devices. Controls, touch input, recovery and update instructions vary by board. Use the dyad.ink instructions above for firmware updates.

- [Architecture](contributing/architecture.md) · [Activities](activity-manager.md) · [Web endpoints](webserver-endpoints.md)
- [Plugins](sd-plugins.md) · [Plugin events](plugin-events.md) · [Hyphenation](hyphenation-trie-format.md)
- [Translation guide](translators.md) · [Internationalisation](i18n.md) · [CrossPoint contribution guides](contributing/)
