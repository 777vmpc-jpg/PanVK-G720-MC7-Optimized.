package dev.nxnative.android;

import java.util.List;
import java.util.Map;

public final class MaliStagingReadinessTest {
    static Map<String,String> facts() {
        return Readiness.merge("vk.instance=1.4.0\nvk.api=1.3.278\nqueue.graphicsCompute=1\n"
            + "feature.timelineSemaphore=1\nfeature.dynamicRendering=1\next.VK_KHR_swapchain=1\n"
            + "ext.VK_KHR_map_memory2=1\nfeature.descriptorBindingSampledImageUpdateAfterBind=1\n"
            + "feature.descriptorBindingPartiallyBound=1\nfeature.runtimeDescriptorArray=1\n"
            + "driver.id=9\ngpu.vendor=0x13b5\nfeature.bufferDeviceAddress=1\n"
            + "memory.maliStaging=1\nmemory.placedUsable=0\nmemory.type.0=flags=0x7,heap=0\n",7.1,36);
    }
    static void require(boolean condition,String message) {
        if(!condition) throw new AssertionError(message);
    }
    static boolean fail(Map<String,String> f) {
        return Readiness.any(Readiness.evaluate(f,List.of()),Readiness.Status.FAIL);
    }
    public static void main(String[] args) {
        Map<String,String> f=facts();
        require(!fail(f),"P32 report must accept the selected Mali staging backend");
        require(!f.containsKey("ext.VK_EXT_map_memory_placed"),"must not fabricate extension");
        require("0".equals(f.get("memory.placedUsable")),"must preserve native probe result");
        List<Readiness.Check> stagingChecks=Readiness.evaluate(f,List.of());
        require(stagingChecks.stream().filter(c->c.title.equals("Mali staging") && c.status==Readiness.Status.PASS).count()==1,"one explicit Mali staging PASS row: "+stagingChecks);
        require(stagingChecks.stream().noneMatch(c->c.title.equals("Placed memory maps")),"no obsolete placed-maps row on staging path: "+stagingChecks);
        f=facts(); f.remove("ext.VK_KHR_map_memory2"); require(fail(f),"missing map2 must retain native check");
        for(String key:List.of("memory.maliStaging","driver.id","gpu.vendor","feature.bufferDeviceAddress","memory.type.0")){
            f=facts(); f.remove(key); require(fail(f),"missing "+key+" must not bypass");
        }
        f=facts(); f.put("memory.maliStaging","0"); require(fail(f),"disabled staging");
        f=facts(); f.put("driver.id","20"); require(fail(f),"non-ARM driver");
        f=facts(); f.put("memory.type.0","flags=0x1,heap=0"); require(fail(f),"no coherent host-visible memory");
        f=facts(); f.put("feature.timelineSemaphore","0"); require(fail(f),"unrelated real missing feature must fail");
        f=facts(); f.put("error","device failed"); require(fail(f),"driver error must not be hidden");
        System.out.println("PASS: MC7 Mali staging readiness regressions");
    }
}
