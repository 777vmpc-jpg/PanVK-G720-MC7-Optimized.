# MLNative — Mali Edition

Independent Android project based on Peanuts Native / NXNative commit e446caefbb24 (0.1.10).

Initial build configuration uses the upstream supported development variant:
- Launcher label: MLNative
- Application ID: dev.nxnative.android.mlnative (separate from the installed original)
- Version: 0.1.0
- Generic host, bundled build kits, ARM64
- Mali-G720 MC7, Vulkan vendor driver ID 9, original rendering resolution.
- Root is not required by the app or driver.

Gradle arguments: -PnxApp=peanuts -PnxAppId=mlnative -PnxLabel=MLNative -PnxVersion=0.1.0 -PnxVersionCode=1 -PnxGenericHost=true -PnxKits=bundled

The next source migration must audit JNI symbols, native library names, package strings, exported component names, authorities, update distribution and save migration before adopting dev.mlnative.android. Do not globally replace ABI strings or shader version stamps. Preserve upstream attribution and licenses. The official app and its data must not be overwritten.

This branch records build configuration only; it does not contain the upstream application source or a compiled APK.
