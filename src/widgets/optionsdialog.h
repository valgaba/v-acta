#ifndef OPTIONSDIALOG_H
#define OPTIONSDIALOG_H

#include "capture/videodeviceinfo.h"
#include "core/SettingsManager.h"
#include "widgets/dialogframe.h"

class Button;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSlider;
class QSpinBox;
class QVBoxLayout;

/* Opciones de V-ACTA: audio, resumen de la camara de entrada y ajustes de la
   grabacion de salida. La resolucion y FPS de la camara se cambian en
   Propiedades; aqui solo se muestra su formato efectivo. */

class OptionsDialog : public DialogFrame
{
    Q_OBJECT

public:
    explicit OptionsDialog(QWidget *parent = nullptr,
                           const VideoFormatInfo &inputFormat = VideoFormatInfo(),
                           const QSize &canvasSize = QSize());
    ~OptionsDialog() override;

private:
    QWidget *createSection(const QString &title, QVBoxLayout **sectionLayout);
    void populateAudioDevices();
    void populateCodecs();
    void populateResolutionChoices();
    void populateFpsChoices();
    void updateInputSummary();
    void updateRelationship();
    void updateQualityHint();
    void applyRecommendedOutput();
    void loadFromSettings();
    bool saveToSettings();

    AppConfig m_config;
    VideoFormatInfo m_inputFormat;
    QSize m_canvasSize;

    QComboBox *m_audioSource = nullptr;
    QComboBox *m_sampleRate = nullptr;
    QComboBox *m_channels = nullptr;
    QSlider *m_volume = nullptr;
    QLabel *m_volumeValue = nullptr;
    QSpinBox *m_offset = nullptr;

    QLabel *m_inputSummary = nullptr;
    QLabel *m_inputDetails = nullptr;
    QLabel *m_relationship = nullptr;
    QLabel *m_qualityHint = nullptr;

    QComboBox *m_format = nullptr;
    QComboBox *m_codec = nullptr;
    QComboBox *m_quality = nullptr;
    QComboBox *m_resolution = nullptr;
    QComboBox *m_fps = nullptr;
    QLineEdit *m_directory = nullptr;
    QLineEdit *m_prefix = nullptr;
    Button *m_recommended = nullptr;
};

#endif // OPTIONSDIALOG_H
