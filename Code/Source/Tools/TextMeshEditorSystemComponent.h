
#pragma once

#include <AzToolsFramework/API/ToolsApplicationAPI.h>

#include <Clients/TextMeshSystemComponent.h>

namespace TextMesh
{
    /// System component for TextMesh editor
    class TextMeshEditorSystemComponent
        : public TextMeshSystemComponent
        , protected AzToolsFramework::EditorEvents::Bus::Handler
    {
        using BaseSystemComponent = TextMeshSystemComponent;
    public:
        AZ_COMPONENT_DECL(TextMeshEditorSystemComponent);

        static void Reflect(AZ::ReflectContext* context);

        TextMeshEditorSystemComponent();
        ~TextMeshEditorSystemComponent();

    private:
        static void GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided);
        static void GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible);
        static void GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required);
        static void GetDependentServices(AZ::ComponentDescriptor::DependencyArrayType& dependent);

        // AZ::Component
        void Activate() override;
        void Deactivate() override;
    };
} // namespace TextMesh
