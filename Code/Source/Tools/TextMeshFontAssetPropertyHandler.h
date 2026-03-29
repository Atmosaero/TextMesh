/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzToolsFramework/UI/PropertyEditor/PropertyEditorAPI.h>

#include <AzCore/Memory/SystemAllocator.h>
#include <AzCore/std/functional.h>
#include <AzCore/std/string/string.h>

#include <QWidget>

namespace AzQtComponents
{
    class BrowseEdit;
}

namespace TextMesh
{
    class TextMeshFontAssetCtrl
        : public QWidget
    {
    public:
        AZ_CLASS_ALLOCATOR(TextMeshFontAssetCtrl, AZ::SystemAllocator);

        explicit TextMeshFontAssetCtrl(QWidget* parent = nullptr);

        AZStd::string GetValue() const;
        void SetValue(const AZStd::string& value);
        void SetValueByUser(const AZStd::string& value);

        QWidget* GetFirstInTabOrder() const;
        QWidget* GetLastInTabOrder() const;
        void UpdateTabOrder() const;
        void SetValueChangedCallback(AZStd::function<void()> callback);

    private:
        void OpenAssetPicker();
        void OnTextEdited(const QString& text);

        AzQtComponents::BrowseEdit* m_browseEdit = nullptr;
        AZStd::function<void()> m_valueChangedCallback;
    };

    class TextMeshFontAssetPropertyHandler
        : public AzToolsFramework::PropertyHandler<AZStd::string, TextMeshFontAssetCtrl>
    {
    public:
        AZ_CLASS_ALLOCATOR(TextMeshFontAssetPropertyHandler, AZ::SystemAllocator);

        AZ::u32 GetHandlerName() const override;
        bool AutoDelete() const override;
        QWidget* GetFirstInTabOrder(TextMeshFontAssetCtrl* widget) override;
        QWidget* GetLastInTabOrder(TextMeshFontAssetCtrl* widget) override;
        void UpdateWidgetInternalTabbing(TextMeshFontAssetCtrl* widget) override;

        QWidget* CreateGUI(QWidget* parent) override;
        void WriteGUIValuesIntoProperty(size_t index, TextMeshFontAssetCtrl* GUI, property_t& instance, AzToolsFramework::InstanceDataNode* node) override;
        bool ReadValuesIntoGUI(size_t index, TextMeshFontAssetCtrl* GUI, const property_t& instance, AzToolsFramework::InstanceDataNode* node) override;

        static void Register();
        static void Unregister();

    private:
        static TextMeshFontAssetPropertyHandler* s_instance;
    };
} // namespace TextMesh
