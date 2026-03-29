
#include <AzCore/Serialization/SerializeContext.h>
#include "TextMeshEditorSystemComponent.h"
#include "TextMeshFontAssetPropertyHandler.h"

#include <TextMesh/TextMeshTypeIds.h>

namespace TextMesh
{
    AZ_COMPONENT_IMPL(TextMeshEditorSystemComponent, "TextMeshEditorSystemComponent",
        TextMeshEditorSystemComponentTypeId, BaseSystemComponent);

    void TextMeshEditorSystemComponent::Reflect(AZ::ReflectContext* context)
    {
        if (auto serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<TextMeshEditorSystemComponent, TextMeshSystemComponent>()
                ->Version(0);
        }
    }

    TextMeshEditorSystemComponent::TextMeshEditorSystemComponent() = default;

    TextMeshEditorSystemComponent::~TextMeshEditorSystemComponent() = default;

    void TextMeshEditorSystemComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        BaseSystemComponent::GetProvidedServices(provided);
        provided.push_back(AZ_CRC_CE("TextMeshEditorService"));
    }

    void TextMeshEditorSystemComponent::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        BaseSystemComponent::GetIncompatibleServices(incompatible);
        incompatible.push_back(AZ_CRC_CE("TextMeshEditorService"));
    }

    void TextMeshEditorSystemComponent::GetRequiredServices([[maybe_unused]] AZ::ComponentDescriptor::DependencyArrayType& required)
    {
        BaseSystemComponent::GetRequiredServices(required);
    }

    void TextMeshEditorSystemComponent::GetDependentServices([[maybe_unused]] AZ::ComponentDescriptor::DependencyArrayType& dependent)
    {
        BaseSystemComponent::GetDependentServices(dependent);
    }

    void TextMeshEditorSystemComponent::Activate()
    {
        TextMeshSystemComponent::Activate();
        TextMeshFontAssetPropertyHandler::Register();
        AzToolsFramework::EditorEvents::Bus::Handler::BusConnect();
    }

    void TextMeshEditorSystemComponent::Deactivate()
    {
        AzToolsFramework::EditorEvents::Bus::Handler::BusDisconnect();
        TextMeshFontAssetPropertyHandler::Unregister();
        TextMeshSystemComponent::Deactivate();
    }

} // namespace TextMesh
