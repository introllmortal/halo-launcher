/* Copyright 2013-2021 MultiMC Contributors
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "PageDialog.h"

#include <QDialogButtonBox>
#include <QEvent>
#include <QKeyEvent>
#include <QPushButton>
#include <QVBoxLayout>

#include "Application.h"
#include "settings/SettingsObject.h"

#include "ui/widgets/PageContainer.h"
#include "ui/widgets/UiAnimations.h"

PageDialog::PageDialog(BasePageProvider* pageProvider, QString defaultId, QWidget* parent)
    : QDialog(parent), m_pageProvider(pageProvider)
{
    setWindowTitle(pageProvider ? pageProvider->dialogTitle() : QString());
    m_container = new PageContainer(pageProvider, std::move(defaultId), this);

    auto* mainLayout = new QVBoxLayout(this);

    auto* focusStealer = new QPushButton(this);
    mainLayout->addWidget(focusStealer);
    focusStealer->setDefault(true);
    focusStealer->hide();

    mainLayout->addWidget(m_container);
    mainLayout->setSpacing(0);
    mainLayout->setContentsMargins(0, 0, 0, 0);

    setLayout(mainLayout);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Help | QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    m_buttons->setContentsMargins(0, 0, 6, 6);
    m_container->addButtons(m_buttons);
    retranslateUi();

    connect(m_buttons->button(QDialogButtonBox::Ok), &QPushButton::clicked, this, &PageDialog::accept);
    connect(m_buttons->button(QDialogButtonBox::Cancel), &QPushButton::clicked, this, &PageDialog::reject);
    connect(m_buttons->button(QDialogButtonBox::Help), &QPushButton::clicked, m_container, &PageContainer::help);

    UiAnimations::installButtonHoverGlow(m_buttons->button(QDialogButtonBox::Ok), 7.0, 130);
    UiAnimations::installButtonHoverGlow(m_buttons->button(QDialogButtonBox::Cancel), 7.0, 130);
    UiAnimations::installButtonHoverGlow(m_buttons->button(QDialogButtonBox::Help), 7.0, 130);

    restoreGeometry(QByteArray::fromBase64(APPLICATION->settings()->get("PagedGeometry").toString().toUtf8()));
}

void PageDialog::retranslateUi()
{
    if (m_pageProvider) {
        setWindowTitle(m_pageProvider->dialogTitle());
    }
    if (m_buttons) {
        if (auto* okBtn = m_buttons->button(QDialogButtonBox::Ok)) {
            okBtn->setText(tr("&OK"));
        }
        if (auto* cancelBtn = m_buttons->button(QDialogButtonBox::Cancel)) {
            cancelBtn->setText(tr("&Cancel"));
        }
        if (auto* helpBtn = m_buttons->button(QDialogButtonBox::Help)) {
            helpBtn->setText(tr("Help"));
        }
    }
}

void PageDialog::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QDialog::changeEvent(event);
}

void PageDialog::accept()
{
    if (handleClose())
        QDialog::accept();
}

void PageDialog::closeEvent(QCloseEvent* event)
{
    if (handleClose())
        QDialog::closeEvent(event);
}

bool PageDialog::handleClose()
{
    qDebug() << "Paged dialog close requested";
    if (!m_container->prepareToClose())
        return false;

    qDebug() << "Paged dialog close approved";
    APPLICATION->settings()->set("PagedGeometry", QString::fromUtf8(saveGeometry().toBase64()));
    qDebug() << "Paged dialog geometry saved";

    emit applied();
    return true;
}
