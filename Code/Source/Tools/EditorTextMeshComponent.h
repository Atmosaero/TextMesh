/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <TextMesh/TextMeshComponent.h>

#include <AtomLyIntegration/CommonFeatures/Material/MaterialAssignment.h>
#include <AtomLyIntegration/CommonFeatures/Material/MaterialComponentBus.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Component/TickBus.h>
#include <AzToolsFramework/ToolsComponents/EditorComponentBase.h>

namespace TextMesh
{
    class TextMeshRenderProxy;

    class EditorTextMeshComponent
        : public AzToolsFramework::Components::EditorComponentBase
        , private AZ::TickBus::Handler
        , private AZ::TransformNotificationBus::Handler
        , private AZ::Render::MaterialConsumerRequestBus::Handler
        , private AZ::Render::MaterialComponentNotificationBus::Handler
    {
    public:
        AZ_EDITOR_COMPONENT(EditorTextMeshComponent, TextMeshEditorComponentTypeId, AzToolsFramework::Components::EditorComponentBase);
        ~EditorTextMeshComponent() override;

        static void Reflect(AZ::ReflectContext* context);
        static bool VersionConverter(AZ::SerializeContext& context, AZ::SerializeContext::DataElementNode& classElement);

        static void GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided);
        static void GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible);
        static void GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required);
        static void GetDependentServices(AZ::ComponentDescriptor::DependencyArrayType& dependent);

        void Activate() override;
        void Deactivate() override;
        void BuildGameEntity(AZ::Entity* gameEntity) override;

    private:
        AZ::Crc32 AddEditorMaterialComponent();
        bool HasEditorMaterialComponent() const;
        AZ::u32 GetEditorMaterialComponentVisibility() const;
        void SyncFontPathToConfiguration();
        AZ::Render::MaterialAssignmentMap GetCurrentMaterialMap() const;
        void ApplyCurrentMaterials();
        AZ::u32 OnConfigurationChanged();
        void OnTick(float deltaTime, AZ::ScriptTimePoint time) override;
        void OnTransformChanged(const AZ::Transform& local, const AZ::Transform& world) override;
        AZ::Render::MaterialAssignmentId FindMaterialAssignmentId(
            AZ::Render::MaterialAssignmentLodIndex lod, const AZStd::string& label) const override;
        AZ::Render::MaterialAssignmentLabelMap GetMaterialLabels() const override;
        AZ::Render::MaterialAssignmentMap GetDefaultMaterialMap() const override;
        AZStd::unordered_set<AZ::Name> GetModelUvNames() const override;
        void OnMaterialsEdited() override;
        void OnMaterialsUpdated(const AZ::Render::MaterialAssignmentMap& materials) override;
        void OnMaterialPropertiesUpdated(const AZ::Render::MaterialAssignmentMap& materials) override;
        void RefreshPreview();

        AZStd::string m_fontPath = "@engroot@/Assets/Engine/Fonts/default.font";
        TextMeshConfiguration m_configuration;
        TextMeshRenderProxy* m_renderProxy = nullptr;
        bool m_addMaterialComponentQueued = false;
    };
} // namespace TextMesh
