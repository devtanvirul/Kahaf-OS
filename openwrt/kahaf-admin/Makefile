include $(TOPDIR)/rules.mk

PKG_NAME:=kahaf-admin
PKG_VERSION:=0.6.0
PKG_RELEASE:=1
PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)

include $(INCLUDE_DIR)/package.mk

define Package/kahaf-admin
  SECTION:=admin
  CATEGORY:=Administration
  TITLE:=Kahaf private admin worker
  USERID:=kahaf:kahaf
  DEPENDS:=+libopenssl +libsqlite3
endef

define Package/kahaf-admin/description
  Local C worker and opt-in procd service. Optional private HTTPS.
endef

define Package/kahaf-admin/conffiles
/etc/config/kahaf
endef

define Build/Prepare
	$(INSTALL_DIR) $(PKG_BUILD_DIR)
	$(CP) ./src/backend ./src/native ./src/panel $(PKG_BUILD_DIR)/
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra \
		$(PKG_BUILD_DIR)/panel/adapter.c $(TARGET_LDFLAGS) -o $(PKG_BUILD_DIR)/panel.cgi
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra -DPANEL_LIBRARY \
		$(PKG_BUILD_DIR)/panel/*.c $(TARGET_LDFLAGS) -lssl -lcrypto -o $(PKG_BUILD_DIR)/httpsd
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 \
		-ffunction-sections -fdata-sections -Werror=implicit-function-declaration \
		$(PKG_BUILD_DIR)/backend/*.c $(PKG_BUILD_DIR)/native/*.c \
		$(TARGET_LDFLAGS) -Wl,--gc-sections -lsqlite3 -lcrypto \
		-o $(PKG_BUILD_DIR)/kahaf-admin
endef

define Package/kahaf-admin/install
	$(INSTALL_DIR) $(1)/usr/share/kahaf/panel
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/panel/index.html $(PKG_BUILD_DIR)/panel/app.js $(PKG_BUILD_DIR)/panel/style.css $(1)/usr/share/kahaf/panel/
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/panel/enroll.html $(PKG_BUILD_DIR)/panel/enroll.js $(1)/usr/share/kahaf/panel/
	$(INSTALL_DIR) $(1)/etc/init.d $(1)/etc/config
	$(INSTALL_BIN) ./files/kahaf.init $(1)/etc/init.d/kahaf
	$(INSTALL_BIN) ./files/kahaf-https.init $(1)/etc/init.d/kahaf-https
	$(INSTALL_CONF) ./files/kahaf.config $(1)/etc/config/kahaf
	$(INSTALL_DIR) $(1)/usr/libexec/kahaf
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/panel.cgi $(1)/usr/libexec/kahaf/panel.cgi
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/httpsd $(1)/usr/libexec/kahaf/httpsd
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-admin $(1)/usr/libexec/kahaf/admin
endef

$(eval $(call BuildPackage,kahaf-admin))
