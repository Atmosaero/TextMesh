
#include "TextMeshModuleInterface.h"
#include <AzCore/Memory/Memory.h>

#include <TextMesh/TextMeshTypeIds.h>

#include <TextMesh/TextMeshComponent.h>
#include <Clients/TextMeshSystemComponent.h>

namespace TextMesh
{
    AZ_TYPE_INFO_WITH_NAME_IMPL(TextMeshModuleInterface,
        "TextMeshModuleInterface", TextMeshModuleInterfaceTypeId);
    AZ_RTTI_NO_TYPE_INFO_IMPL(TextMeshModuleInterface, AZ::Module);
    AZ_CLASS_ALLOCATOR_IMPL(TextMeshModuleInterface, AZ::SystemAllocator);

    TextMeshModuleInterface::TextMeshModuleInterface()
    {
        // Push results of [MyComponent]::CreateDescriptor() into m_descriptors here.
        // Add ALL components descriptors associated with this gem to m_descriptors.
        // This will associate the AzTypeInfo information for the components with the the SerializeContext, BehaviorContext and EditContext.
        // This happens through the [MyComponent]::Reflect() function.
        m_descriptors.insert(m_descriptors.end(), {
            TextMeshComponent::CreateDescriptor(),
            TextMeshSystemComponent::CreateDescriptor(),
            });
    }

    AZ::ComponentTypeList TextMeshModuleInterface::GetRequiredSystemComponents() const
    {
        return AZ::ComponentTypeList{
            azrtti_typeid<TextMeshSystemComponent>(),
        };
    }
} // namespace TextMesh
