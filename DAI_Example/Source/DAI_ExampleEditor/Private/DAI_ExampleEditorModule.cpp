#include "Modules/ModuleManager.h"
#include "DAIFontDPISettingsCustomization.h"

class FDAIExampleEditorModule : public FDefaultModuleImpl
{
public:
    virtual void StartupModule() override
    {
        DAIFontDPISettings::Register();
    }
    virtual void ShutdownModule() override
    {
        DAIFontDPISettings::Unregister();
    }
};

IMPLEMENT_MODULE(FDAIExampleEditorModule, DAI_ExampleEditor)
