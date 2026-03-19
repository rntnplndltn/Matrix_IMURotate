/*
 * Qmi8658Rotation.cpp
 *
 * Compilation Unit für den Qmi8658Rotation-Usermod.
 * Enthält ausschließlich:
 *   – die PROGMEM-Definition des statischen Namens-Strings
 *   – das REGISTER_USERMOD-Macro, das WLED den Usermod bekannt macht
 *
 * Die gesamte Logik befindet sich in QMI8658_Rotation.h.
 */

#include "wled.h"
#include "QMI8658_Rotation.h"

// Definition des PROGMEM-Strings (Deklaration steht in der Klasse)
const char Qmi8658Rotation::_name[] PROGMEM = "Qmi8658Rotation";

// Statische Instanz + Registrierung beim UsermodManager
static Qmi8658Rotation qmi8658_rotation;
REGISTER_USERMOD(qmi8658_rotation);