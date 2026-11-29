// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "MSALoginDialog.h"
#include "Application.h"
#include "settings/SettingsObject.h"

#include "ui_MSALoginDialog.h"

#include "DesktopServices.h"
#include "minecraft/auth/AuthFlow.h"

#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QPainter>
#include <QPixmap>
#include <QSize>
#include <QUrl>
#include <QtWidgets/QPushButton>

#include "qrencode.h"

MSALoginDialog::MSALoginDialog(QWidget* parent) : QDialog(parent), ui(new Ui::MSALoginDialog)
{
    ui->setupUi(this);

    // make font monospace
    QFont font;
    font.setPixelSize(ui->code->fontInfo().pixelSize());
    font.setFamily(APPLICATION->settings()->get("ConsoleFont").toString());
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    ui->code->setFont(font);

    connect(ui->copyCode, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(ui->code->text()); });
    connect(ui->loginButton, &QPushButton::clicked, this, [this] {
        if (m_url.isValid()) {
            if (!DesktopServices::openUrl(m_url)) {
                QApplication::clipboard()->setText(m_url.toString());
            }
        }
    });

    auto* cancelButton = ui->buttonBox->button(QDialogButtonBox::Cancel);
    cancelButton->setText(tr("Cancel"));
    connect(cancelButton, &QPushButton::clicked, this, &MSALoginDialog::reject);
}

void MSALoginDialog::reject()
{
    cleanupAuthTasks(true);
    QDialog::reject();
}

int MSALoginDialog::exec()
{
    m_authflowFailed = false;
    m_devicecodeFailed = false;

    // Setup the login task and start it
    m_account = MinecraftAccount::createBlank(m_accountType);
    m_devicecode_data = AccountData();
    m_devicecode_data.type = m_accountType;
    m_devicecode_data.internalId = m_account->internalId();

    m_authflow_task = m_account->login(false);
    connect(m_authflow_task.get(), &Task::failed, this, [this](const QString& reason) { handleTaskFailure(false, reason); });
    connect(m_authflow_task.get(), &Task::succeeded, this, [this]() { handleTaskSuccess(false); });
    connect(m_authflow_task.get(), &Task::aborted, this, &MSALoginDialog::reject);
    connect(m_authflow_task.get(), &Task::status, this, &MSALoginDialog::onAuthFlowStatus);
    connect(m_authflow_task.get(), &AuthFlow::authorizeWithBrowser, this, &MSALoginDialog::authorizeWithBrowser);
    connect(m_authflow_task.get(), &AuthFlow::authorizeWithBrowserWithExtra, this, &MSALoginDialog::authorizeWithBrowserWithExtra);

    m_devicecode_task.reset(new AuthFlow(&m_devicecode_data, AuthFlow::Action::DeviceCode));
    connect(m_devicecode_task.get(), &Task::failed, this, [this](const QString& reason) { handleTaskFailure(true, reason); });
    connect(m_devicecode_task.get(), &Task::succeeded, this, [this]() { handleTaskSuccess(true); });
    connect(m_devicecode_task.get(), &Task::aborted, this, &MSALoginDialog::reject);
    connect(m_devicecode_task.get(), &Task::status, this, &MSALoginDialog::onDeviceFlowStatus);
    connect(m_devicecode_task.get(), &AuthFlow::authorizeWithBrowser, this, &MSALoginDialog::authorizeWithBrowser);
    connect(m_devicecode_task.get(), &AuthFlow::authorizeWithBrowserWithExtra, this, &MSALoginDialog::authorizeWithBrowserWithExtra);
    QMetaObject::invokeMethod(m_authflow_task.get(), &Task::start, Qt::QueuedConnection);
    QMetaObject::invokeMethod(m_devicecode_task.get(), &Task::start, Qt::QueuedConnection);

    return QDialog::exec();
}

MSALoginDialog::~MSALoginDialog()
{
    cleanupAuthTasks(true);
    delete ui;
}

namespace {
QString formatRedError(const QString& reason)
{
    const auto lines = reason.split('\n');
    QString processed;
    for (const auto& line : lines) {
        if (!line.isEmpty()) {
            processed += "<font color='red'>" + line.toHtmlEscaped() + "</font><br />";
        } else {
            processed += "<br />";
        }
    }
    return processed;
}
}  // namespace

void MSALoginDialog::cleanupAuthTasks(bool detachAccountTask)
{
    if (m_authflow_task) {
        disconnect(m_authflow_task.get(), nullptr, this, nullptr);
    }
    if (m_devicecode_task) {
        disconnect(m_devicecode_task.get(), nullptr, this, nullptr);
    }
    if (detachAccountTask && m_account) {
        m_account->detachCurrentTask();
    }
    if (m_authflow_task && m_authflow_task->isRunning()) {
        m_authflow_task->abort();
    }
    if (m_devicecode_task && m_devicecode_task->isRunning()) {
        m_devicecode_task->abort();
    }
}

void MSALoginDialog::handleTaskSuccess(bool isDeviceFlow)
{
    cleanupAuthTasks(true);
    if (isDeviceFlow && m_account) {
        const QString preservedInternalId = m_account->internalId();
        *m_account->accountData() = m_devicecode_data;
        m_account->accountData()->internalId = preservedInternalId;
    }
    accept();
}

void MSALoginDialog::handleTaskFailure(bool isDeviceFlow, const QString& reason)
{
    const QString processed = formatRedError(reason);

    if (isDeviceFlow) {
        m_devicecodeFailed = true;
        if (m_devicecode_task) {
            disconnect(m_devicecode_task.get(), nullptr, this, nullptr);
        }
        ui->stackedWidget->setCurrentIndex(0);
        ui->status->setText(processed);
        if (m_devicecode_task) {
            ui->loadingLabel->setText(m_devicecode_task->getStatus());
        }
    } else {
        m_authflowFailed = true;
        if (m_authflow_task) {
            disconnect(m_authflow_task.get(), nullptr, this, nullptr);
        }
        ui->stackedWidget2->setCurrentIndex(0);
        ui->status2->setText(processed);
    }
}

void MSALoginDialog::onTaskFailed(QString reason)
{
    m_authflowFailed = true;
    m_devicecodeFailed = true;
    if (m_authflow_task) {
        disconnect(m_authflow_task.get(), nullptr, this, nullptr);
    }
    if (m_devicecode_task) {
        disconnect(m_devicecode_task.get(), nullptr, this, nullptr);
    }
    ui->stackedWidget->setCurrentIndex(0);
    ui->status->setText(formatRedError(reason));
    auto task = m_authflow_task;
    if (!task || task->failReason().isEmpty()) {
        task = m_devicecode_task;
    }
    if (task) {
        ui->loadingLabel->setText(task->getStatus());
    }
}

void MSALoginDialog::authorizeWithBrowser(const QUrl& url)
{
    ui->stackedWidget2->setCurrentIndex(1);
    ui->stackedWidget2->adjustSize();
    ui->stackedWidget2->updateGeometry();
    this->adjustSize();
    ui->loginButton->setToolTip(QString("<div style='width: 200px;'>%1</div>").arg(url.toString()));
    m_url = url;
}

void paintQR(QPainter& painter, const QSize canvasSize, const QString& data, QColor fg)
{
    const auto* qr = QRcode_encodeString(data.toUtf8().constData(), 0, QRecLevel::QR_ECLEVEL_M, QRencodeMode::QR_MODE_8, 1);
    if (!qr) {
        qWarning() << "Unable to encode" << data << "as QR code";
        return;
    }

    painter.setPen(Qt::NoPen);
    painter.setBrush(fg);

    // Make sure the QR code fits in the canvas with some padding
    const auto qrSize = qr->width;
    const auto canvasWidth = canvasSize.width();
    const auto canvasHeight = canvasSize.height();
    const auto scale = 0.8 * std::min(canvasWidth / qrSize, canvasHeight / qrSize);

    // Find an offset to center it in the canvas
    const auto offsetX = (canvasWidth - qrSize * scale) / 2;
    const auto offsetY = (canvasHeight - qrSize * scale) / 2;

    for (int y = 0; y < qrSize; y++) {
        for (int x = 0; x < qrSize; x++) {
            auto shouldFillIn = qr->data[y * qrSize + x] & 1;
            if (shouldFillIn) {
                QRectF r(offsetX + x * scale, offsetY + y * scale, scale, scale);
                painter.drawRects(&r, 1);
            }
        }
    }
}

void MSALoginDialog::authorizeWithBrowserWithExtra(QString url, QString code, [[maybe_unused]] int expiresIn)
{
    ui->stackedWidget->setCurrentIndex(1);
    ui->stackedWidget->adjustSize();
    ui->stackedWidget->updateGeometry();
    this->adjustSize();

    const auto linkString = QString("<a href=\"%1\">%2</a>").arg(url, url);
    if (url == m_linkUrl && !code.isEmpty()) {
        const QString param = (m_accountType == AccountType::Ely) ? QStringLiteral("user_code") : QStringLiteral("otc");
        url += QString("?%1=%2").arg(param, code);
    }
    ui->code->setText(code);

    auto size = QSize(150, 150);
    QPixmap pixmap(size);
    pixmap.fill(Qt::white);

    QPainter painter(&pixmap);
    paintQR(painter, size, url, Qt::black);

    // Set the generated pixmap to the label
    ui->qr->setPixmap(pixmap);

    ui->qrMessage->setText(tr("Open %1 or scan the QR and enter the above code if needed.").arg(linkString));
}

void MSALoginDialog::onDeviceFlowStatus(QString status)
{
    ui->stackedWidget->setCurrentIndex(0);
    ui->stackedWidget->adjustSize();
    ui->stackedWidget->updateGeometry();
    this->adjustSize();
    ui->status->setText(status);
}

void MSALoginDialog::onAuthFlowStatus(QString status)
{
    ui->stackedWidget2->setCurrentIndex(0);
    ui->stackedWidget2->adjustSize();
    ui->stackedWidget2->updateGeometry();
    this->adjustSize();
    ui->status2->setText(status);
}

// Public interface
MinecraftAccountPtr MSALoginDialog::newAccount(QWidget* parent)
{
    MSALoginDialog dlg(parent);
    if (dlg.exec() == QDialog::Accepted) {
        return dlg.m_account;
    }
    return nullptr;
}
