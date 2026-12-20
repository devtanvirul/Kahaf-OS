include $(TOPDIR)/rules.mk

PKG_NAME:=kahaf-admin
PKG_VERSION:=0.1.0
PKG_RELEASE:=1
PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)

include $(INCLUDE_DIR)/package.mk

define Package/kahaf-admin
  SECTION:=admin
  CATEGORY:=Administration
  TITLE:=Kahaf private admin worker
  DEPENDS:=+libopenssl +libsqlite3
endef

define Package/kahaf-admin/description
  Local C worker for a trusted supervisor. No standalone listener or autostart.
endef

define Build/Prepare
	$(INSTALL_DIR) $(PKG_BUILD_DIR)
	$(CP) ./src/backend ./src/native $(PKG_BUILD_DIR)/
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 \
		-ffunction-sections -fdata-sections -Werror=implicit-function-declaration \
		$(PKG_BUILD_DIR)/backend/*.c $(PKG_BUILD_DIR)/native/*.c \
		$(TARGET_LDFLAGS) -Wl,--gc-sections -lsqlite3 -lcrypto \
		-o $(PKG_BUILD_DIR)/kahaf-admin
endef

define Package/kahaf-admin/install
	$(INSTALL_DIR) $(1)/usr/libexec/kahaf
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-admin $(1)/usr/libexec/kahaf/admin
endef

$(eval $(call BuildPackage,kahaf-admin))
