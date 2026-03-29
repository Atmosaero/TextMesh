
#include "TextMeshSystemComponent.h"

#include <TextMesh/TextMeshTypeIds.h>

#include <AzCore/Serialization/SerializeContext.h>

namespace TextMesh
{
    AZ_COMPONENT_IMPL(TextMeshSystemComponent, "TextMeshSystemComponent",
        TextMeshSystemComponentTypeId);

    void TextMeshSystemComponent::Reflect(AZ::ReflectContext* context)
    {
        if (auto serializeContext = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serializeContext->Class<TextMeshSystemComponent, AZ::Component>()
                ->Version(0)
                ;
        }
    }

    void TextMeshSystemComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("TextMeshService"));
    }

    void TextMeshSystemComponent::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        incompatible.push_back(AZ_CRC_CE("TextMeshService"));
    }

    void TextMeshSystemComponent::GetRequiredServices([[maybe_unused]] AZ::ComponentDescriptor::DependencyArrayType& required)
    {
    }

    void TextMeshSystemComponent::GetDependentServices([[maybe_unused]] AZ::ComponentDescriptor::DependencyArrayType& dependent)
    {
    }

    TextMeshSystemComponent::TextMeshSystemComponent()
    {
        if (TextMeshInterface::Get() == nullptr)
        {
            TextMeshInterface::Register(this);
        }
    }

    TextMeshSystemComponent::~TextMeshSystemComponent()
    {
        if (TextMeshInterface::Get() == this)
        {
            TextMeshInterface::Unregister(this);
        }
    }

    void TextMeshSystemComponent::Init()
    {
    }

    void TextMeshSystemComponent::Activate()
    {
        TextMeshRequestBus::Handler::BusConnect();
        AZ::TickBus::Handler::BusConnect();
    }

    void TextMeshSystemComponent::Deactivate()
    {
        AZ::TickBus::Handler::BusDisconnect();
        TextMeshRequestBus::Handler::BusDisconnect();
    }

    void TextMeshSystemComponent::OnTick([[maybe_unused]] float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
    }

} // namespace TextMesh
