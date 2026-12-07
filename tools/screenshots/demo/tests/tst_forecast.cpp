#include "Forecast.h"

#include <QTest>

using namespace aurora;

class TestForecast : public QObject
{
    Q_OBJECT
private slots:
    void startsEmpty()
    {
        const Forecast forecast;
        QVERIFY(forecast.hours().isEmpty());
        QCOMPARE(forecast.trend(), 0.0);
    }

    void followsFallingPressure()
    {
        Forecast forecast;
        const QDateTime start{QDate{2026, 3, 1}, QTime{6, 0}};
        for (int i{0}; i < 6; ++i) {
            forecast.addReading({.time = start.addSecs(i * 3600), .temperature = 4.0, .humidity = 80.0,
                                 .pressure = 1012.0 - i, .windSpeed = 3.0});
        }
        QVERIFY(forecast.trend() < 0.0);
    }

    void forecastsSixHours()
    {
        Forecast forecast;
        forecast.addReading({.time = QDateTime::currentDateTime(), .temperature = 2.0, .humidity = 70.0,
                             .pressure = 1008.0, .windSpeed = 5.0});
        QCOMPARE(forecast.hours().size(), 6);
    }

    void roundsTemperatures()
    {
        Forecast forecast;
        forecast.addReading({.time = QDateTime::currentDateTime(), .temperature = 2.4, .humidity = 70.0,
                             .pressure = 1008.0, .windSpeed = 5.0});
        QCOMPARE(forecast.hours().first().toMap().value("temperature").toDouble(), 2.5);
    }

    void clearsOnANewStation()
    {
        Forecast forecast;
        forecast.addReading({.time = QDateTime::currentDateTime(), .temperature = 2.0, .humidity = 70.0,
                             .pressure = 1008.0, .windSpeed = 5.0});
        forecast.setStation("Tromsø");
        QVERIFY(forecast.hours().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestForecast)
#include "tst_forecast.moc"
