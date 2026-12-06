#include <assert.h>
#include "mc7_b20_attachment.h"
int main(void){
    VkImageCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.tiling=VK_IMAGE_TILING_OPTIMAL,.samples=VK_SAMPLE_COUNT_1_BIT,.extent={128,128,1},.arrayLayers=1,.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
    assert(b20_attachment_candidate(&c));
    c.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    assert(b20_attachment_candidate(&c));
    c.usage=VK_IMAGE_USAGE_SAMPLED_BIT;assert(!b20_attachment_candidate(&c));
    c.usage|=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    c.flags=VK_IMAGE_CREATE_ALIAS_BIT;assert(!b20_attachment_candidate(&c));c.flags=0;
    c.extent.width=4096;assert(!b20_attachment_candidate(&c));c.extent.width=128;
    c.samples=VK_SAMPLE_COUNT_4_BIT;assert(!b20_attachment_candidate(&c));c.samples=VK_SAMPLE_COUNT_1_BIT;
    VkExternalMemoryImageCreateInfo ex={.sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};c.pNext=&ex;assert(!b20_attachment_candidate(&c));
    VkImageCompressionControlEXT ic={.sType=VK_STRUCTURE_TYPE_IMAGE_COMPRESSION_CONTROL_EXT};c.pNext=&ic;assert(!b20_attachment_candidate(&c));
    VkImageFormatListCreateInfo l={.sType=VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO};c.pNext=&l;assert(b20_attachment_candidate(&c));
    VkPhysicalDeviceImageCompressionControlFeaturesEXT f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT,.imageCompressionControl=VK_TRUE};
    assert(b20_compression_feature(&f));f.imageCompressionControl=VK_FALSE;assert(!b20_compression_feature(&f));assert(!b20_compression_feature(0));
    return 0;
}
