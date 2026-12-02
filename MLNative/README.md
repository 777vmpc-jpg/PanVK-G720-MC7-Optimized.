# MLNative — Mali Edition

Independent Android project based on Peanuts Native / NXNative commit e446caefbb24 (0.1.10).

Initial build configuration uses the upstream supported development variant with an independent application ID applied by apply_identity.py:
- Launcher label: MLNative
- Application ID: dev.mlnative.android (separate from the installed original)
- Version: 0.1.0
- Generic host, bundled build kits, ARM64
- Mali-G720 MC7, Vulkan vendor driver ID 9, original rendering resolution.
- Root is not required by the app or driver.

Gradle arguments: -PnxApp=peanuts -PnxAppId=mlnative -PnxLabel=MLNative -PnxVersion=0.1.0 -PnxVersionCode=1 -PnxGenericHost=true -PnxKits=bundled

Further internal name migration must audit JNI symbols, native library names, package strings, exported component names, authorities, update distribution and save migration before changing internal Java/JNI names. Do not globally replace ABI strings or shader version stamps. Preserve upstream attribution and licenses. The official app and its data must not be overwritten.

CI checks out the exact upstream commit and applies the identity overlay before compiling the actual native packer and APK. The initial APK includes TOTK and FC27. The internal Java namespace and JNI names remain upstream-compatible. This branch does not vendor the entire upstream source. The build has not yet been validated on Mali.
