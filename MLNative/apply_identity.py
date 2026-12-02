#!/usr/bin/env python3
"""Apply MLNative identity to a clean pinned upstream checkout; never rewrite JNI ABI."""
import pathlib, sys
root=pathlib.Path(sys.argv[1])
def replace(path, old, new):
    p=root/path
    s=p.read_text()
    if s.count(old)!=1:
        raise SystemExit(f"Unexpected upstream content: {path}: {old}")
    p.write_text(s.replace(old,new))
replace("android/app/settings.gradle", "rootProject.name = 'nxnative'", "rootProject.name = 'MLNative'")
replace("android/app/build.gradle", 'applicationId nxLive ?', "applicationId nxAppId == 'mlnative' ? 'dev.mlnative.android' : nxLive ?")
replace("android/app/build.gradle", 'resValue \'string\', \'app_name\', nxPlay', "resValue 'string', 'app_name', nxAppId == 'mlnative' ? 'MLNative' : nxPlay")
replace("android/app/build.gradle", 'rename { nxRelease ?', "rename { nxAppId == 'mlnative' ? \"MLNative-${nxVersion}.apk\" : nxRelease ?")
replace("android/app/src/main/AndroidManifest.xml", 'android:label="Peanuts Miis"', 'android:label="MLNative Miis"')
replace("android/app/src/main/AndroidManifest.xml", 'android:taskAffinity="dev.peanuts.companion"', 'android:taskAffinity="${applicationId}.companion"')
print("MLNative application identity applied. JNI namespace and shader ABI unchanged.")
