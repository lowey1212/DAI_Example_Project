#include "DAIFontDPISettingsCustomization.h"

#include "DetailLayoutBuilder.h"
#include "Engine/UserInterfaceSettings.h"
#include "IDetailCustomization.h"
#include "IDetailPropertyRow.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"

namespace DAIFontDPISettings
{
namespace
{
bool bRegistered = false;

class FCustomization : public IDetailCustomization
{
public:
    static TSharedRef<IDetailCustomization> MakeInstance()
    {
        return MakeShared<FCustomization>();
    }

    virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override
    {
        const TSharedRef<IPropertyHandle> Toggle = Builder.GetProperty(TEXT("bUseCustomFontDPI"));
        if (!Toggle->IsValidHandle()) return;

        for (bool bCustom : {false, true})
        {
            const FName Name = bCustom ? TEXT("CustomFontDPI") : TEXT("FontDPIPreset");
            const TSharedRef<IPropertyHandle> Property = Builder.GetProperty(Name);
            if (!Property->IsValidHandle()) continue;
            if (IDetailPropertyRow* Row = Builder.EditDefaultProperty(Property))
            {
                // The expression parser treats an unavailable/mixed value as an
                // invalid operand (especially the preset's !bUseCustomFontDPI).
                // Retain the normal property widgets, transactions and config
                // handling, but defer both rows until the toggle is readable.
                // Keep the handle wrapper alive with the row. Its underlying
                // property node is weak and becomes invalid when the panel clears.
                Row->EditCondition(TAttribute<bool>::CreateLambda([Toggle, bCustom]()
                {
                    bool bValue = false;
                    return Toggle->IsValidHandle()
                        && Toggle->GetValue(bValue) == FPropertyAccess::Success
                        && bValue == bCustom;
                }), FOnBooleanValueChanged(), ECustomEditConditionMode::Override);
                Row->EditConditionHides(true);
            }
        }
    }
};
}

void Register()
{
    auto& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
    PropertyEditor.RegisterCustomClassLayout(UUserInterfaceSettings::StaticClass()->GetFName(),
        FOnGetDetailCustomizationInstance::CreateStatic(&FCustomization::MakeInstance));
    bRegistered = true;
    PropertyEditor.NotifyCustomizationModuleChanged();
}

void Unregister()
{
    if (bRegistered && FModuleManager::Get().IsModuleLoaded(TEXT("PropertyEditor")))
    {
        auto& PropertyEditor = FModuleManager::GetModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
        PropertyEditor.UnregisterCustomClassLayout(UUserInterfaceSettings::StaticClass()->GetFName());
        if (!IsEngineExitRequested()) PropertyEditor.NotifyCustomizationModuleChanged();
    }
    bRegistered = false;
}
}
