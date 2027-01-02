include $(TOPDIR)/rules.mk

PKG_NAME:=kahaf-admin
PKG_VERSION:=0.71.1
PKG_RELEASE:=1
PKG_BUILD_DIR:=$(BUILD_DIR)/$(PKG_NAME)-$(PKG_VERSION)

include $(INCLUDE_DIR)/package.mk

define Package/kahaf-admin
  SECTION:=admin
  CATEGORY:=Administration
  TITLE:=Kahaf private admin worker
  USERID:=kahaf:kahaf
  DEPENDS:=+libopenssl +libsqlite3 +ca-bundle
endef

define Package/kahaf-admin/description
  Local C worker and opt-in procd service. Optional private HTTPS.
  The billing writer and the customer portal are separate opt-in programs.
  So are the traffic collector and access enforcement, which use the nftables
  of the image.
endef

define Package/kahaf-admin/conffiles
/etc/config/kahaf
endef

# Everything the customer portal links besides its own directory.
PORTAL_UNITS:=backend/billing backend/storage backend/registry policy/portal policy/portal_page \
	policy/portal_settings policy/payment_note policy/leases policy/guard policy/guest_code policy/payqr policy/claims policy/words

# A running LuCI offers the page after the next sign-in. OpenWrt enables the
# start scripts of a new package only, not those that an update adds.
define Package/kahaf-admin/postinst
#!/bin/sh
[ -n "$${IPKG_INSTROOT}" ] || {
	rm -f /tmp/luci-indexcache.*
	[ ! -x /etc/init.d/rpcd ] || /etc/init.d/rpcd reload 2>/dev/null
	for one in tunnel luci renewal ports addresses bot drive; do /etc/init.d/kahaf-$$one enable; done
}
exit 0
endef

define Package/kahaf-admin/postrm
#!/bin/sh
[ -n "$${IPKG_INSTROOT}" ] || {
	rm -f /tmp/luci-indexcache.*
	[ ! -x /etc/init.d/rpcd ] || /etc/init.d/rpcd reload 2>/dev/null
}
exit 0
endef

define Build/Prepare
	$(INSTALL_DIR) $(PKG_BUILD_DIR)
	$(CP) ./src/backend ./src/native ./src/policy ./src/panel ./src/billing ./src/portal ./src/traffic ./src/enforce ./src/ports ./src/bot ./src/control ./src/setup ./src/drive ./src/look $(PKG_BUILD_DIR)/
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
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra -DBILLING_WRITER \
		-ffunction-sections -fdata-sections -Werror=implicit-function-declaration \
		$(PKG_BUILD_DIR)/backend/*.c $(PKG_BUILD_DIR)/policy/*.c \
		$(PKG_BUILD_DIR)/native/credentials.c $(PKG_BUILD_DIR)/native/service.c $(PKG_BUILD_DIR)/native/status.c \
		$(TARGET_LDFLAGS) -Wl,--gc-sections -lsqlite3 -lcrypto \
		-o $(PKG_BUILD_DIR)/kahaf-billing
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra -DPANEL_LIBRARY -DPANEL_BILLING \
		-DASSETS='"/usr/share/kahaf/billing/"' \
		$(PKG_BUILD_DIR)/panel/*.c $(TARGET_LDFLAGS) -lssl -lcrypto -o $(PKG_BUILD_DIR)/httpsd-billing
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra \
		-ffunction-sections -fdata-sections -Werror=implicit-function-declaration \
		-I$(PKG_BUILD_DIR)/policy $(PKG_BUILD_DIR)/portal/*.c \
		$(patsubst %,$(PKG_BUILD_DIR)/%.c,$(PORTAL_UNITS)) \
		$(TARGET_LDFLAGS) -Wl,--gc-sections -lsqlite3 -o $(PKG_BUILD_DIR)/kahaf-portal
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra \
		-ffunction-sections -fdata-sections -Werror=implicit-function-declaration \
		$(PKG_BUILD_DIR)/traffic/*.c \
		$(addprefix $(PKG_BUILD_DIR)/policy/,usage.c rollup.c collector.c scheduler.c usage_store.c traffic_state.c hours.c live_state.c) \
		$(TARGET_LDFLAGS) -Wl,--gc-sections -lsqlite3 -o $(PKG_BUILD_DIR)/kahaf-traffic
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra \
		-ffunction-sections -fdata-sections -Werror=implicit-function-declaration \
		$(PKG_BUILD_DIR)/enforce/*.c $(addprefix $(PKG_BUILD_DIR)/traffic/,nft.c split.c follow.c) \
		$(addprefix $(PKG_BUILD_DIR)/backend/,billing.c storage.c registry.c) \
		$(addprefix $(PKG_BUILD_DIR)/policy/,clock.c rates.c traffic_state.c payqr.c payment_note.c) \
		$(TARGET_LDFLAGS) -Wl,--gc-sections -lsqlite3 -o $(PKG_BUILD_DIR)/kahaf-policy
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra \
		-Werror=implicit-function-declaration \
		$(PKG_BUILD_DIR)/ports/*.c $(addprefix $(PKG_BUILD_DIR)/traffic/,nft.c split.c) \
		$(PKG_BUILD_DIR)/policy/foreign.c $(TARGET_LDFLAGS) -o $(PKG_BUILD_DIR)/kahaf-ports
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra \
		-Werror=implicit-function-declaration \
		$(addprefix $(PKG_BUILD_DIR)/control/,main.c tool.c lookup.c guard.c wifi.c radio.c guest.c reach.c dhcp.c uplink.c schedule.c setting.c firmware.c) $(TARGET_LDFLAGS) -o $(PKG_BUILD_DIR)/kahaf-control
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra \
		-Werror=implicit-function-declaration \
		$(PKG_BUILD_DIR)/setup/main.c $(PKG_BUILD_DIR)/control/tool.c $(TARGET_LDFLAGS) -lcrypto -o $(PKG_BUILD_DIR)/kahaf-setup
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra -DPANEL_LIBRARY -DPANEL_BILLING -DPANEL_BOT \
		-ffunction-sections -fdata-sections -Werror=implicit-function-declaration \
		$(PKG_BUILD_DIR)/bot/*.c $(PKG_BUILD_DIR)/panel/adapter.c \
		$(addprefix $(PKG_BUILD_DIR)/policy/,bot_link.c) $(PKG_BUILD_DIR)/backend/admin.c \
		$(TARGET_LDFLAGS) -Wl,--gc-sections -lssl -lcrypto -o $(PKG_BUILD_DIR)/kahaf-bot
	$(TARGET_CC) $(TARGET_CPPFLAGS) $(TARGET_CFLAGS) -std=c11 -Wall -Wextra \
		-Werror=implicit-function-declaration -DKAHAF_VERSION='"$(PKG_VERSION)"' \
		$(PKG_BUILD_DIR)/drive/*.c $(PKG_BUILD_DIR)/bot/json.c $(PKG_BUILD_DIR)/control/tool.c $(PKG_BUILD_DIR)/policy/drive_state.c \
		$(TARGET_LDFLAGS) -lsqlite3 -lssl -lcrypto -o $(PKG_BUILD_DIR)/kahaf-drive
endef

define Package/kahaf-admin/install
	$(INSTALL_DIR) $(1)/usr/share/kahaf/panel
	# Only the packed copies. The plain ones would take the same place again.
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/panel/*.gz $(1)/usr/share/kahaf/panel/
	$(INSTALL_DIR) $(1)/usr/share/kahaf/billing
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/panel/index.html.gz $(PKG_BUILD_DIR)/billing/*.gz $(1)/usr/share/kahaf/billing/
	$(INSTALL_DIR) $(1)/usr/share/kahaf/look
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/look/* $(1)/usr/share/kahaf/look/
	$(INSTALL_DIR) $(1)/etc/init.d $(1)/etc/config
	$(INSTALL_BIN) ./files/kahaf.init $(1)/etc/init.d/kahaf
	$(INSTALL_BIN) ./files/kahaf-https.init $(1)/etc/init.d/kahaf-https
	$(INSTALL_BIN) ./files/kahaf-portal.init $(1)/etc/init.d/kahaf-portal
	$(INSTALL_BIN) ./files/kahaf-traffic.init $(1)/etc/init.d/kahaf-traffic
	$(INSTALL_BIN) ./files/kahaf-policy.init $(1)/etc/init.d/kahaf-policy
	$(INSTALL_BIN) ./files/kahaf-ports.init $(1)/etc/init.d/kahaf-ports
	$(INSTALL_BIN) ./files/kahaf-addresses.init $(1)/etc/init.d/kahaf-addresses
	$(INSTALL_BIN) ./files/kahaf-control.init $(1)/etc/init.d/kahaf-control
	$(INSTALL_BIN) ./files/kahaf-tunnel.init $(1)/etc/init.d/kahaf-tunnel
	$(INSTALL_BIN) ./files/kahaf-luci.init $(1)/etc/init.d/kahaf-luci
	$(INSTALL_BIN) ./files/kahaf-renewal.init $(1)/etc/init.d/kahaf-renewal
	$(INSTALL_BIN) ./files/kahaf-bot.init $(1)/etc/init.d/kahaf-bot
	$(INSTALL_BIN) ./files/kahaf-drive.init $(1)/etc/init.d/kahaf-drive
	$(INSTALL_DIR) $(1)/etc/uci-defaults
	$(INSTALL_DATA) ./files/kahaf-luci.defaults $(1)/etc/uci-defaults/95_kahaf_luci
	$(INSTALL_CONF) ./files/kahaf.config $(1)/etc/config/kahaf
	$(INSTALL_DIR) $(1)/lib/upgrade/keep.d
	$(INSTALL_DATA) ./files/kahaf.keep $(1)/lib/upgrade/keep.d/kahaf
	$(INSTALL_DIR) $(1)/usr/libexec/kahaf
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/panel.cgi $(1)/usr/libexec/kahaf/panel.cgi
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/httpsd $(1)/usr/libexec/kahaf/httpsd
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-admin $(1)/usr/libexec/kahaf/admin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-billing $(1)/usr/libexec/kahaf/billing
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/httpsd-billing $(1)/usr/libexec/kahaf/httpsd-billing
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-portal $(1)/usr/libexec/kahaf/portal
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-traffic $(1)/usr/libexec/kahaf/traffic
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-policy $(1)/usr/libexec/kahaf/policy
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-ports $(1)/usr/libexec/kahaf/ports
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-control $(1)/usr/libexec/kahaf/control
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-bot $(1)/usr/libexec/kahaf/bot
	# LuCI setup page. rpcd finds the helper by its place and offers it as "kahaf".
	$(INSTALL_DIR) $(1)/usr/libexec/rpcd $(1)/usr/share/luci/menu.d $(1)/usr/share/rpcd/acl.d $(1)/www/luci-static/resources/view/kahaf
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-setup $(1)/usr/libexec/rpcd/kahaf
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/kahaf-drive $(1)/usr/libexec/rpcd/kahaf-drive
	$(INSTALL_DATA) ./files/luci/menu.json $(1)/usr/share/luci/menu.d/kahaf.json
	$(INSTALL_DATA) ./files/luci/acl.json $(1)/usr/share/rpcd/acl.d/kahaf.json
	$(INSTALL_DATA) ./files/luci/setup.js $(1)/www/luci-static/resources/view/kahaf/setup.js
	$(INSTALL_DIR) $(1)/www/luci-static/resources/kahaf
	$(INSTALL_DATA) ./files/luci/customer.js $(1)/www/luci-static/resources/kahaf/customer.js
	$(INSTALL_DATA) ./files/luci/remote.js $(1)/www/luci-static/resources/kahaf/remote.js
	$(INSTALL_DATA) ./files/luci/drive.js $(1)/www/luci-static/resources/kahaf/drive.js
	$(INSTALL_DATA) ./files/luci/script.js $(1)/www/luci-static/resources/kahaf/script.js
endef

$(eval $(call BuildPackage,kahaf-admin))
