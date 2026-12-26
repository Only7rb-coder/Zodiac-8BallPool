# Zygisk module layout

The release packager creates a minimal module ZIP for installation through the
Magisk manager or KernelSU manager with ZygiskNext:

```text
zodiac8bp-v<version>.zip
├── module.prop
└── zygisk
    ├── arm64-v8a.so
    └── armeabi-v7a.so
```

The `.so` files are stripped release copies of `libzodiac.so`, renamed by
`scripts/package_module.sh`. Do not commit compiled libraries here.

The legacy nested form `zygisk/<abi>/libzodiac.so` is invalid. Recovery-only
`META-INF` files are intentionally omitted: KernelSU does not support custom
recovery installation, and this package does not ship a recovery installer.
