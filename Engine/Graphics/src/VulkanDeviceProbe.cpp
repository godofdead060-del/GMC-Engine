#include "gmc/core/Log.hpp"
#if defined(__ANDROID__) && defined(GMC_HAS_VULKAN)
#include <vulkan/vulkan.h>
namespace gmc::graphics {
bool ProbeVulkanDevice(){
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};app.pApplicationName="Games Master Creator";app.apiVersion=VK_API_VERSION_1_0;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ci.pApplicationInfo=&app;
    VkInstance instance=VK_NULL_HANDLE;
    if(vkCreateInstance(&ci,nullptr,&instance)!=VK_SUCCESS){gmc::Log::Write(gmc::LogLevel::Warning,"Vulkan instance creation failed.");return false;}
    std::uint32_t count=0;const auto result=vkEnumeratePhysicalDevices(instance,&count,nullptr);vkDestroyInstance(instance,nullptr);
    const bool ok=result==VK_SUCCESS&&count>0;
    gmc::Log::Write(ok?gmc::LogLevel::Info:gmc::LogLevel::Warning,ok?"Vulkan device found.":"No Vulkan device found.");return ok;
}}
#else
namespace gmc::graphics { bool ProbeVulkanDevice(){return false;} }
#endif
