/*
 * Copyright 2020 Han Young <hanyoung@protonmail.com>
 * Copyright 2020 Devin Lin <espidev@gmail.com>
 * Copyright 2019 Nick Reitemeyer <nick.reitemeyer@web.de>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "alarmmodel.h"
#include "kclockdsettings.h"
#include "kclockrunner.h"
#include "kclocksettingsadaptor.h"
#include "timermodel.h"
#include "utilities.h"
#include "version.h"
#include "xdgportal.h"

#include <KAboutData>
#include <KConfig>
#include <KCrash>
#include <KDBusService>
#include <KLocalizedContext>
#include <KLocalizedString>
#include <KSandbox>

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>

QCommandLineParser *createParser()
{
    QCommandLineParser *parser = new QCommandLineParser;
    parser->addOption(QCommandLineOption(QStringLiteral("no-powerdevil"), i18n("Don’t use PowerDevil for alarms if it is available")));
    parser->addHelpOption();
    return parser;
}

int main(int argc, char *argv[])
{
    QApplication::setDesktopSettingsAware(false);
    QApplication app(argc, argv);

    KLocalizedString::setApplicationDomain("kclockd");
    KAboutData aboutData(QStringLiteral("kclockd"),
                         QStringLiteral("KClock daemon"),
                         QStringLiteral(KCLOCK_VERSION_STRING),
                         QStringLiteral("KClock daemon"),
                         KAboutLicense::GPL,
                         i18n("© 2020–2026 KDE Community"));
    aboutData.addAuthor(i18n("Devin Lin"), QLatin1String(), QStringLiteral("devin@kde.org"));
    aboutData.addAuthor(i18n("Han Young"), QLatin1String(), QStringLiteral("hanyoung@protonmail.com"));
    aboutData.addAuthor(i18n("Kai Uwe Broulik"), i18nc("Author", "Desktop Integration"), QStringLiteral("kde@broulik.de"));
    KAboutData::setApplicationData(aboutData);

    KCrash::initialize();

    // ~~~~ Parse command line arguments ~~~~
    {
        QScopedPointer<QCommandLineParser> parser(createParser());
        parser->process(app);

        if (parser->isSet(QStringLiteral("no-powerdevil"))) {
            Utilities::disablePowerDevil(true);
        }
    }

    // only allow one instance
    KDBusService service(KDBusService::Unique);

    // kclockd is only reachable over D-Bus, so there is no point in outliving the bus
    // (for example a dbus-run-session based nested session that has ended)
    QDBusConnection::sessionBus().connect(QString(),
                                          QStringLiteral("/org/freedesktop/DBus/Local"),
                                          QStringLiteral("org.freedesktop.DBus.Local"),
                                          QStringLiteral("Disconnected"),
                                          &app,
                                          SLOT(quit()));

    qDebug() << "Starting kclockd" << KCLOCK_VERSION_STRING;

    // initialize models
    new KClockSettingsAdaptor(KClockSettings::self());
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/Settings"), KClockSettings::self());

    new KClockRunner(&app);

    // save config
    QObject::connect(KClockSettings::self(), &KClockSettings::timeFormatChanged, KClockSettings::self(), &KClockSettings::save);
    QObject::connect(KClockSettings::self(), &KClockSettings::timerNotificationChanged, KClockSettings::self(), &KClockSettings::save);

    // start alarm polling
    auto *alarmModel = AlarmModel::instance();
    alarmModel->configureWakeups();
    auto *timerModel = TimerModel::instance();

    // Only request autostart while there is work that actually needs it
    if (KSandbox::isFlatpak()) {
        auto *portalInterface = new XDGPortal(&app);
        QObject::connect(portalInterface, &XDGPortal::requestStarted, &Utilities::instance(), &Utilities::inhibitExit);
        QObject::connect(portalInterface, &XDGPortal::requestFinished, &Utilities::instance(), &Utilities::uninhibitExit);

        const auto updateAutostart = [portalInterface, alarmModel, timerModel] {
            portalInterface->setAutostart(alarmModel->hasEnabledAlarms() || timerModel->hasActiveTimers());
        };
        QObject::connect(alarmModel, &AlarmModel::activeStateChanged, &app, updateAutostart);
        QObject::connect(timerModel, &TimerModel::activeStateChanged, &app, updateAutostart);
        updateAutostart();
    }

    return app.exec();
}
