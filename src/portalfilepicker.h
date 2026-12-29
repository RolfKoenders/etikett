#pragma once

#include <QVariantMap>

#include "filepicker.h"

class QDBusPendingCallWatcher;

// The desktop's own dialogs through xdg-desktop-portal. From Omacut (MIT, David
// Heinemeier Hansson), whose picker survives a portal that stops answering or
// is replaced while the dialog is up; the kinds of files are Etikett's.
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(QObject *parent = nullptr);
    ~PortalFilePicker() override;

    void open(const QString &kind, const QString &purpose) override;
    void save(const QString &kind, const QString &purpose, const QString &suggestedName) override;

private slots:
    void handleResponse(uint response, const QVariantMap &results);

private:
    void requestFile(const QString &method, const QString &title, QVariantMap options, const QString &purpose);
    bool connectToRequestPath(const QString &path);
    void clearPending();
    // Best-effort Close of the pending portal request, if there is one.
    void closePendingRequest();

    QString m_pendingPath;
    QString m_pendingPurpose;
    // Bumped per request, so a late reply for a replaced request is ignored.
    int m_pendingGeneration = 0;
    QDBusPendingCallWatcher *m_pendingWatcher = nullptr;
};
