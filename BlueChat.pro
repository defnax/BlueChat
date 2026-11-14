!include("../Common/retroshare_plugin.pri"): error("Could not include file ../Common/retroshare_plugin.pri")

CONFIG(debug, debug|release) {
	BLUECHAT_BUILD_MODE = debug
} else {
	BLUECHAT_BUILD_MODE = release
}
BLUECHAT_GENERATED_DIR = $$OUT_PWD/temp/qt$${QT_MAJOR_VERSION}/$${BLUECHAT_BUILD_MODE}
OBJECTS_DIR = $$BLUECHAT_GENERATED_DIR/obj
MOC_DIR = $$BLUECHAT_GENERATED_DIR/moc
RCC_DIR = $$BLUECHAT_GENERATED_DIR/qrc
UI_DIR = $$BLUECHAT_GENERATED_DIR/ui

greaterThan(QT_MAJOR_VERSION, 4) {
	QT += widgets
}
QT += network
CONFIG += qt uic qrc resources c++17
DESTDIR = lib
TARGET = BlueChat

INCLUDEPATH += $$PWD $$PWD/services
DEPENDPATH  += ../../libretroshare/src
INCLUDEPATH += ../../libretroshare/src
INCLUDEPATH += ../../retroshare-gui/src ../../retroshare-gui/src/gui

win32 {
	QMAKE_CXXFLAGS *= -Wall
}

SOURCES = BlueChatPlugin.cpp \
          services/BlueChatProtocol.cc \
          services/BlueChatMarkup.cc \
          services/BlueChatMesh.cc \
          services/rsBlueChatItems.cc \
          services/p3BlueChat.cc \
          gui/BlueChatComposer.cpp \
          gui/BlueChatMainPage.cpp \
          gui/BlueChatSettings.cpp \
          gui/BlueChatSettingsDialog.cpp \
          gui/BlueChatUserNotify.cpp \
          gui/ColorPaletteDialog.cpp \
          gui/CreateRoomDialog.cpp \
          gui/EmojiStickerPicker.cpp \
          gui/AddRoleDialog.cpp \
          gui/InviteDialog.cpp \
          gui/JoinRoomDialog.cpp \
          gui/ModerationDialog.cpp \
          gui/PictureViewerDialog.cpp \
          gui/RoomSettingsDialog.cpp

HEADERS = BlueChatPlugin.h \
          interface/rsBlueChat.h \
          services/BlueChatProtocol.h \
          services/BlueChatMarkup.h \
          services/BlueChatMesh.h \
          services/rsBlueChatItems.h \
          services/p3BlueChat.h \
          gui/BlueChatComposer.h \
          gui/BlueChatMainPage.h \
          gui/BlueChatNotify.h \
          gui/BlueChatSettings.h \
          gui/BlueChatSettingsDialog.h \
          gui/BlueChatUserNotify.h \
          gui/ColorPaletteDialog.h \
          gui/CreateRoomDialog.h \
          gui/EmojiStickerPicker.h \
          gui/AddRoleDialog.h \
          gui/InviteDialog.h \
          gui/JoinRoomDialog.h \
          gui/ModerationDialog.h \
          gui/PictureViewerDialog.h \
          gui/RoomSettingsDialog.h

FORMS = gui/BlueChatMainPage.ui \
        gui/BlueChatSettingsDialog.ui \
        gui/ColorPaletteDialog.ui \
        gui/CreateRoomDialog.ui \
        gui/EmojiStickerPicker.ui \
        gui/AddRoleDialog.ui \
        gui/InviteDialog.ui \
        gui/JoinRoomDialog.ui \
        gui/ModerationDialog.ui \
        gui/PictureViewerDialog.ui \
        gui/RoomSettingsDialog.ui

RESOURCES = gui/BlueChat_images.qrc
