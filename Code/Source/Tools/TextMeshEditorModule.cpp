
#include <TextMesh/TextMeshTypeIds.h>
#include <TextMeshModuleInterface.h>
#include "EditorTextMeshComponent.h"
#include "TextMeshEditorSystemComponent.h"

namespace TextMesh
{
    class TextMeshEditorModule
        : public TextMeshModuleInterface
    {
    public:
        AZ_RTTI(TextMeshEditorModule, TextMeshEditorModuleTypeId, TextMeshModuleInterface);
        AZ_CLASS_ALLOCATOR(TextMeshEditorModule, AZ::SystemAllocator);

        TextMeshEditorModule()
        {
            // Push results of [MyComponent]::CreateDescriptor() into m_descriptors here.
            // Add ALL components descriptors associated with this gem to m_descriptors.
            // This will associate the AzTypeInfo information for the components with the the SerializeContext, BehaviorContext and EditContext.
            // This happens through the [MyComponent]::Reflect() function.
            m_descriptors.insert(m_descriptors.end(), {
                EditorTextMeshComponent::CreateDescriptor(),
                TextMeshEditorSystemComponent::CreateDescriptor(),
            });
        }

        /**
         * Add required SystemComponents to the SystemEntity.
         * Non-SystemComponents should not be added here
         */
        AZ::ComponentTypeList GetRequiredSystemComponents() const override
        {
            return AZ::ComponentTypeList {
                azrtti_typeid<TextMeshEditorSystemComponent>(),
            };
        }
    };
}// namespace TextMesh

#if defined(O3DE_GEM_NAME)
AZ_DECLARE_MODULE_CLASS(AZ_JOIN(Gem_, O3DE_GEM_NAME, _Editor), TextMesh::TextMeshEditorModule)
#else
AZ_DECLARE_MODULE_CLASS(Gem_TextMesh_Editor, TextMesh::TextMeshEditorModule)
#endif
