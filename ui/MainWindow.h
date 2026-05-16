#pragma once

#include "WiFiTool/AppController.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QWidget>

#include <array>
#include <functional>

class QMouseEvent;

class ScoreChart final : public QWidget {
public:
    explicit ScoreChart(QWidget* parent = nullptr);
    void setScores(std::vector<wifi::ChannelScore> scores);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::vector<wifi::ChannelScore> scores_;
};

class OccupancyChart final : public QWidget {
public:
    explicit OccupancyChart(QWidget* parent = nullptr);
    void setData(wifi::ScanResult scan, std::vector<wifi::ChannelScore> scores);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    wifi::ScanResult scan_;
    std::vector<wifi::ChannelScore> scores_;
    int selectedBand_ = 1;

    void mousePressEvent(QMouseEvent* event) override;
};

class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(QWidget* parent = nullptr);

private:
    QLineEdit* hostEdit_ = nullptr;
    QLineEdit* userEdit_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QLineEdit* hostKeyEdit_ = nullptr;
    QLineEdit* plinkEdit_ = nullptr;
    QLineEdit* countryEdit_ = nullptr;
    QDoubleSpinBox* interferenceWeightEdit_ = nullptr;
    QDoubleSpinBox* densityWeightEdit_ = nullptr;
    QDoubleSpinBox* strongSignalWeightEdit_ = nullptr;
    QDoubleSpinBox* dfsWeightEdit_ = nullptr;
    QDoubleSpinBox* regulatoryWeightEdit_ = nullptr;
    QDoubleSpinBox* stabilityWeightEdit_ = nullptr;
    QCheckBox* sampleCheck_ = nullptr;
    QLabel* routerInfoLabel_ = nullptr;
    QLabel* recommendationLabel_ = nullptr;
    QTableWidget* networksTable_ = nullptr;
    QTableWidget* scoresTable_ = nullptr;
    OccupancyChart* occupancyChart_ = nullptr;
    ScoreChart* scoreChart_ = nullptr;
    QPlainTextEdit* logEdit_ = nullptr;
    QPushButton* readRouterButton_ = nullptr;
    QPushButton* scanButton_ = nullptr;
    QPushButton* applyButton_ = nullptr;
    QPushButton* saveConfigButton_ = nullptr;

    wifi::LocalConfig config_;
    wifi::AppRunResult lastResult_;
    bool hasResult_ = false;

    void buildUi();
    void loadConfigToUi();
    void saveConfigFromUi();
    wifi::RouterConnectionOptions routerOptionsFromUi() const;
    wifi::AppRunOptions runOptionsFromUi(bool readRouter, bool applyRouter) const;
    void runReadRouter();
    void runScanAndAnalyze();
    void runApplyRecommendation();
    void renderResult(const wifi::AppRunResult& result);
    void renderRouterStatus(const std::optional<wifi::RouterStatus>& status);
    void renderNetworks(const wifi::ScanResult& scan);
    void renderScores(const wifi::AnalysisResult& analysis);
    void appendLog(const QString& text);
    void runGuarded(const QString& actionName, const std::function<void()>& action);
};
