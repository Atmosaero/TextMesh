/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include "TextMeshFontAssetPropertyHandler.h"

#include <AzQtComponents/Components/Widgets/BrowseEdit.h>
#include <AzToolsFramework/AssetBrowser/AssetPicker/AssetPickerDialog.h>
#include <AzToolsFramework/AssetBrowser/AssetSelectionModel.h>
#include <AzToolsFramework/AssetBrowser/Entries/AssetBrowserEntry.h>
#include <AzToolsFramework/UI/PropertyEditor/PropertyEditorAPI.h>

#include <AzCore/IO/Path/Path.h>
#include <AzCore/Settings/SettingsRegistry.h>
#include <AzCore/Settings/SettingsRegistryMergeUtils.h>
#include <AzCore/std/string/conversions.h>

#include <QHBoxLayout>
#include <QLineEdit>
#include <QRegExp>
#include <cctype>

namespace TextMesh
{
    namespace
    {
        constexpr const char* FontFilterPattern = ".*\\.font$";

        AZStd::string MakePortableAssetPath(AZStd::string_view fullPath)
        {
            AZ::IO::Path normalizedPath(fullPath);
            normalizedPath = normalizedPath.LexicallyNormal();

            AZ::SettingsRegistryInterface* settingsRegistry = AZ::SettingsRegistry::Get();
            if (!settingsRegistry)
            {
                return normalizedPath.Native();
            }

            auto tryMakeAliasPath = [&](AZStd::string_view rootKey, AZStd::string_view aliasPrefix) -> AZStd::string
            {
                AZStd::string rootPath;
                if (!settingsRegistry->Get(rootPath, rootKey))
                {
                    return {};
                }

                AZ::IO::Path normalizedRoot(rootPath);
                normalizedRoot = normalizedRoot.LexicallyNormal();

                const AZStd::string normalizedRootString = normalizedRoot.Native();
                const AZStd::string normalizedFileString = normalizedPath.Native();
                if (normalizedFileString.size() < normalizedRootString.size())
                {
                    return {};
                }

                if (!AZStd::equal(
                        normalizedRootString.begin(), normalizedRootString.end(),
                        normalizedFileString.begin(), normalizedFileString.begin() + normalizedRootString.size(),
                        [](char lhs, char rhs)
                        {
                            return ::tolower(lhs) == ::tolower(rhs);
                        }))
                {
                    return {};
                }

                AZStd::string suffix = normalizedFileString.substr(normalizedRootString.size());
                while (!suffix.empty() && (suffix.front() == '\\' || suffix.front() == '/'))
                {
                    suffix.erase(suffix.begin());
                }

                AZStd::replace(suffix.begin(), suffix.end(), '\\', '/');

                return AZStd::string::format("%.*s/%s", aznumeric_cast<int>(aliasPrefix.size()), aliasPrefix.data(), suffix.c_str());
            };

            if (AZStd::string projectAssetPath = tryMakeAliasPath(AZ::SettingsRegistryMergeUtils::FilePathKey_ProjectPath, "@projectroot@"); !projectAssetPath.empty())
            {
                return projectAssetPath;
            }

            if (AZStd::string engineAssetPath = tryMakeAliasPath(AZ::SettingsRegistryMergeUtils::FilePathKey_EngineRootFolder, "@engroot@"); !engineAssetPath.empty())
            {
                return engineAssetPath;
            }

            return normalizedPath.Native();
        }
    } // namespace

    TextMeshFontAssetPropertyHandler* TextMeshFontAssetPropertyHandler::s_instance = nullptr;

    TextMeshFontAssetCtrl::TextMeshFontAssetCtrl(QWidget* parent)
        : QWidget(parent)
    {
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);

        m_browseEdit = new AzQtComponents::BrowseEdit(this);
        layout->addWidget(m_browseEdit);

        connect(m_browseEdit, &AzQtComponents::BrowseEdit::attachedButtonTriggered, this, &TextMeshFontAssetCtrl::OpenAssetPicker);
        connect(m_browseEdit, &AzQtComponents::BrowseEdit::textEdited, this, &TextMeshFontAssetCtrl::OnTextEdited);
    }

    AZStd::string TextMeshFontAssetCtrl::GetValue() const
    {
        return m_browseEdit->text().toUtf8().constData();
    }

    void TextMeshFontAssetCtrl::SetValue(const AZStd::string& value)
    {
        m_browseEdit->setText(QString::fromUtf8(value.c_str()));
    }

    void TextMeshFontAssetCtrl::SetValueByUser(const AZStd::string& value)
    {
        SetValue(value);
        if (m_valueChangedCallback)
        {
            m_valueChangedCallback();
        }
    }

    QWidget* TextMeshFontAssetCtrl::GetFirstInTabOrder() const
    {
        return m_browseEdit->lineEdit();
    }

    QWidget* TextMeshFontAssetCtrl::GetLastInTabOrder() const
    {
        return m_browseEdit->lineEdit();
    }

    void TextMeshFontAssetCtrl::UpdateTabOrder() const
    {
    }

    void TextMeshFontAssetCtrl::SetValueChangedCallback(AZStd::function<void()> callback)
    {
        m_valueChangedCallback = AZStd::move(callback);
    }

    void TextMeshFontAssetCtrl::OpenAssetPicker()
    {
        AzToolsFramework::AssetBrowser::AssetSelectionModel selection =
            AzToolsFramework::AssetBrowser::AssetSelectionModel::SourceAssetTypeSelection(QRegExp(FontFilterPattern, Qt::CaseInsensitive));
        selection.SetTitle("Select Font Asset");

        const AZStd::string currentValue = GetValue();
        if (!currentValue.empty())
        {
            selection.SetSelectedFilePath(currentValue);
        }

        AzToolsFramework::AssetBrowser::AssetPickerDialog dialog(selection, this);
        if (dialog.exec() != QDialog::Accepted)
        {
            return;
        }

        if (const AzToolsFramework::AssetBrowser::AssetBrowserEntry* result = selection.GetResult(); result != nullptr)
        {
            SetValueByUser(MakePortableAssetPath(result->GetFullPath()));
        }
        else if (!selection.GetSelectedFilePaths().empty())
        {
            SetValueByUser(selection.GetSelectedFilePaths().front());
        }
    }

    void TextMeshFontAssetCtrl::OnTextEdited([[maybe_unused]] const QString& text)
    {
        if (m_valueChangedCallback)
        {
            m_valueChangedCallback();
        }
    }

    AZ::u32 TextMeshFontAssetPropertyHandler::GetHandlerName() const
    {
        return AZ_CRC_CE("TextMeshFontAsset");
    }

    bool TextMeshFontAssetPropertyHandler::AutoDelete() const
    {
        return false;
    }

    QWidget* TextMeshFontAssetPropertyHandler::GetFirstInTabOrder(TextMeshFontAssetCtrl* widget)
    {
        return widget->GetFirstInTabOrder();
    }

    QWidget* TextMeshFontAssetPropertyHandler::GetLastInTabOrder(TextMeshFontAssetCtrl* widget)
    {
        return widget->GetLastInTabOrder();
    }

    void TextMeshFontAssetPropertyHandler::UpdateWidgetInternalTabbing(TextMeshFontAssetCtrl* widget)
    {
        widget->UpdateTabOrder();
    }

    QWidget* TextMeshFontAssetPropertyHandler::CreateGUI(QWidget* parent)
    {
        auto* ctrl = new TextMeshFontAssetCtrl(parent);
        ctrl->SetValueChangedCallback([ctrl]()
        {
            AzToolsFramework::PropertyEditorGUIMessages::Bus::Broadcast(
                &AzToolsFramework::PropertyEditorGUIMessages::Bus::Events::RequestWrite, ctrl);
            AzToolsFramework::PropertyEditorGUIMessages::Bus::Broadcast(
                &AzToolsFramework::PropertyEditorGUIMessages::Bus::Events::RequestPropertyNotify, ctrl);
            AzToolsFramework::PropertyEditorGUIMessages::Bus::Broadcast(
                &AzToolsFramework::PropertyEditorGUIMessages::Bus::Events::OnEditingFinished, ctrl);
        });
        return ctrl;
    }

    void TextMeshFontAssetPropertyHandler::WriteGUIValuesIntoProperty(
        [[maybe_unused]] size_t index,
        TextMeshFontAssetCtrl* GUI,
        property_t& instance,
        [[maybe_unused]] AzToolsFramework::InstanceDataNode* node)
    {
        instance = GUI->GetValue();
    }

    bool TextMeshFontAssetPropertyHandler::ReadValuesIntoGUI(
        [[maybe_unused]] size_t index,
        TextMeshFontAssetCtrl* GUI,
        const property_t& instance,
        [[maybe_unused]] AzToolsFramework::InstanceDataNode* node)
    {
        GUI->SetValue(instance);
        return true;
    }

    void TextMeshFontAssetPropertyHandler::Register()
    {
        if (s_instance == nullptr)
        {
            s_instance = aznew TextMeshFontAssetPropertyHandler();
            AzToolsFramework::PropertyTypeRegistrationMessages::Bus::Broadcast(
                &AzToolsFramework::PropertyTypeRegistrationMessages::Bus::Events::RegisterPropertyType, s_instance);
        }
    }

    void TextMeshFontAssetPropertyHandler::Unregister()
    {
        if (s_instance != nullptr)
        {
            AzToolsFramework::PropertyTypeRegistrationMessages::Bus::Broadcast(
                &AzToolsFramework::PropertyTypeRegistrationMessages::Bus::Events::UnregisterPropertyType, s_instance);
            delete s_instance;
            s_instance = nullptr;
        }
    }
} // namespace TextMesh
