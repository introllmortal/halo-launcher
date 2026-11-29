#include "ClaimAccount.h"
#include <launch/LaunchTask.h>

#include "Application.h"
#include "minecraft/auth/AccountList.h"

ClaimAccount::ClaimAccount(LaunchTask* parent, AuthSessionPtr session) : LaunchStep(parent)
{
    if (session && session->launchMode == LaunchMode::Normal && APPLICATION && APPLICATION->accounts()) {
        auto accounts = APPLICATION->accounts();
        const int accountIndex = accounts->findAccountByProfileId(session->uuid);
        if (accountIndex >= 0) {
            m_account = accounts->at(accountIndex);
        }
    }
}

void ClaimAccount::executeTask()
{
    if (m_account) {
        lock.reset(new UseLock(m_account.get()));
    }
    emitSucceeded();
}

void ClaimAccount::finalize()
{
    lock.reset();
}
