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

#pragma once

#include <QTimer>
#include <QtWidgets/QDialog>

#include "minecraft/auth/AuthFlow.h"
#include "minecraft/auth/MinecraftAccount.h"

namespace Ui {
class MSALoginDialog;
}

class MSALoginDialog : public QDialog {
    Q_OBJECT

   public:
    ~MSALoginDialog();

    static MinecraftAccountPtr newAccount(QWidget* parent);
    int exec() override;

   public slots:
    void reject() override;

   protected:
    explicit MSALoginDialog(QWidget* parent = 0);
    AccountType m_accountType = AccountType::MSA;
    QString m_linkUrl = "https://www.microsoft.com/link";
    Ui::MSALoginDialog* ui;
    MinecraftAccountPtr m_account;

   protected slots:
    void onTaskFailed(QString reason);
    void onDeviceFlowStatus(QString status);
    void onAuthFlowStatus(QString status);
    void authorizeWithBrowser(const QUrl& url);
    void authorizeWithBrowserWithExtra(QString url, QString code, int expiresIn);

   private:
    void cleanupAuthTasks(bool detachAccountTask);
    void handleTaskFailure(bool isDeviceFlow, const QString& reason);
    void handleTaskSuccess(bool isDeviceFlow);

    AccountData m_devicecode_data;
    shared_qobject_ptr<AuthFlow> m_devicecode_task;
    shared_qobject_ptr<AuthFlow> m_authflow_task;
    bool m_authflowFailed = false;
    bool m_devicecodeFailed = false;

    QUrl m_url;
};
