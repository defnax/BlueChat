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
############################ BlueChat own version ################################
# Version numbers are in bluechat_version.h.in; the git commit is read here.
BLUECHAT_GIT_REV = 0000000
exists($$PWD/.git/HEAD) {
	BLUECHAT_GIT_SHA = $$cat($$PWD/.git/HEAD)
	contains(BLUECHAT_GIT_SHA, "ref:"): BLUECHAT_GIT_SHA = $$cat($$PWD/.git/$$last(BLUECHAT_GIT_SHA))
	!isEmpty(BLUECHAT_GIT_SHA): BLUECHAT_GIT_REV = $$str_member($$BLUECHAT_GIT_SHA, 0, 6)
	# re-run qmake on the next "make" after a commit, pull or checkout
	QMAKE_INTERNAL_INCLUDED_FILES += $$PWD/.git/HEAD $$PWD/.git/logs/HEAD
}
QMAKE_SUBSTITUTES += bluechat_version.h.in
INCLUDEPATH += $$OUT_PWD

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
          services/BlueChatDiceRoller.cpp \
          services/BlueChatMesh.cc \
          services/rsBlueChatItems.cc \
          services/p3BlueChat.cc \
          gui/BlueChatComposer.cpp \
          gui/BlueChatMainPage.cpp \
          gui/BlueChatCoreText.cpp \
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
          services/BlueChatDiceRoller.h \
          services/BlueChatMesh.h \
          services/rsBlueChatItems.h \
          services/p3BlueChat.h \
          gui/BlueChatComposer.h \
          gui/BlueChatMainPage.h \
          gui/BlueChatNotify.h \
          gui/BlueChatSafe.h \
          gui/BlueChatCoreText.h \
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

# Translations: lang/BlueChat_<language>.ts, edited with Qt Linguist.
# lrelease runs at build time and the .qm files are built into the plugin
# (":/i18n/BlueChat_<language>.qm"). Refresh the .ts files after changing
# texts with: lupdate BlueChat.pro
TRANSLATIONS += \
            lang/BlueChat_ca_ES.ts \
            lang/BlueChat_cs.ts \
            lang/BlueChat_da.ts \
            lang/BlueChat_de.ts \
            lang/BlueChat_el.ts \
            lang/BlueChat_en.ts \
            lang/BlueChat_es.ts \
            lang/BlueChat_fi.ts \
            lang/BlueChat_fr.ts \
            lang/BlueChat_hu.ts \
            lang/BlueChat_it.ts \
            lang/BlueChat_ja_JP.ts \
            lang/BlueChat_ko.ts \
            lang/BlueChat_nl.ts \
            lang/BlueChat_pl.ts \
            lang/BlueChat_pt_BR.ts \
            lang/BlueChat_ru.ts \
            lang/BlueChat_sv.ts \
            lang/BlueChat_tr.ts \
            lang/BlueChat_zh_CN.ts
CONFIG += lrelease embed_translations
