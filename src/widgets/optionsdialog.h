#ifndef OPTIONSDIALOG_H
#define OPTIONSDIALOG_H

#include "core/SettingsManager.h"
#include "widgets/dialogframe.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSlider;
class QSpinBox;
class QVBoxLayout;

/* Opciones de V-ACTA: audio de la captura y valores por defecto de grabacion.
   Los cambios se guardan en config.json. */

class OptionsDialog : public DialogFrame
{
    Q_OBJECT

public:
    explicit OptionsDialog(QWidget *parent = nullptr);
    ~OptionsDialog() override;

private:
    QWidget *createSection(const QString &title, QVBoxLayout **sectionLayout);
    void populateAudioDevices();
    void populateCodecs();
    void loadFromSettings();
    bool saveToSettings();

    AppConfig m_config;

    QComboBox *m_audioSource = nullptr;
    QComboBox *m_sampleRate = nullptr;
    QComboBox *m_channels = nullptr;
    QSlider *m_volume = nullptr;
    QLabel *m_volumeValue = nullptr;
    QSpinBox *m_offset = nullptr;

    QComboBox *m_format = nullptr;
    QComboBox *m_codec = nullptr;
    QComboBox *m_quality = nullptr;
    QComboBox *m_resolution = nullptr;
    QComboBox *m_fps = nullptr;
    QLineEdit *m_directory = nullptr;
    QLineEdit *m_prefix = nullptr;
};

#endif // OPTIONSDIALOG_H
