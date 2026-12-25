################################################################################
# brisa-texto — Copiar/Colar/Selecionar 2.3 (21/12/2026): substitui area-transf + toque-longo.
# brisa-texto-teste: teste automatizado do Selecionar no tablet (toque virtual pelo uinput; só roda à mão).
# 2.3 (C13): histórico dos últimos 10 textos copiados, só na memória; painel "copiados" (+ copiados-teste).
# 2.4 (25/12): arrastar após o toque longo no GTK 2 (L10), alça do xterm sem atraso (X2), palavra no fim mais rápida.
################################################################################
BRISA_TEXTO_VERSION = 2.4
BRISA_TEXTO_SITE = $(BR2_EXTERNAL_AINOL_PATH)/package/brisa-texto/src
BRISA_TEXTO_SITE_METHOD = local
BRISA_TEXTO_LICENSE = GPL-3.0+
BRISA_TEXTO_DEPENDENCIES = xlib_libX11 xlib_libXfixes xlib_libXtst xlib_libXext xlib_libXi cairo host-pkgconf
define BRISA_TEXTO_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu99 -O2 -Wall -Wno-format-truncation -I$(BR2_EXTERNAL_AINOL_PATH)/package/comum -o $(@D)/brisa-texto $(@D)/brisa-texto.c \
		$$($(PKG_CONFIG_HOST_BINARY) --cflags --libs cairo cairo-xlib x11 xfixes xtst xext xi) -lm $(TARGET_LDFLAGS)
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu99 -O2 -Wall -I$(BR2_EXTERNAL_AINOL_PATH)/package/comum -o $(@D)/brisa-texto-teste $(@D)/brisa-texto-teste.c \
		$$($(PKG_CONFIG_HOST_BINARY) --cflags --libs cairo cairo-xlib x11 xtst xi) -lm $(TARGET_LDFLAGS)
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu99 -O2 -Wall -Wno-format-truncation -I$(BR2_EXTERNAL_AINOL_PATH)/package/comum -o $(@D)/copiados $(@D)/copiados.c \
		$$($(PKG_CONFIG_HOST_BINARY) --cflags --libs cairo cairo-xlib x11) -lm $(TARGET_LDFLAGS)
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu99 -O2 -Wall -Wno-format-truncation -I$(BR2_EXTERNAL_AINOL_PATH)/package/comum -o $(@D)/copiados-teste $(@D)/copiados-teste.c \
		$$($(PKG_CONFIG_HOST_BINARY) --cflags --libs cairo x11 xtst xi) -lm $(TARGET_LDFLAGS)
	# acentos-teste (22/12): est_lookup do estacao.h (teclado virtual: acentos em UTF-8, não Latin-1)
	$(TARGET_CC) $(TARGET_CFLAGS) -std=gnu99 -O2 -Wall -Wno-format-truncation -Wno-unused-function -I$(BR2_EXTERNAL_AINOL_PATH)/package/comum -o $(@D)/acentos-teste $(@D)/acentos-teste.c \
		$$($(PKG_CONFIG_HOST_BINARY) --cflags --libs cairo x11 xtst xi) -lm $(TARGET_LDFLAGS)
endef
# area-transf: nome antigo, para scripts que ainda chamem "area-transf --copia/--mostra"
define BRISA_TEXTO_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/brisa-texto $(TARGET_DIR)/usr/bin/brisa-texto
	$(INSTALL) -D -m 0755 $(@D)/brisa-texto-teste $(TARGET_DIR)/usr/bin/brisa-texto-teste
	ln -sf brisa-texto $(TARGET_DIR)/usr/bin/area-transf
	$(INSTALL) -D -m 0755 $(@D)/copiados $(TARGET_DIR)/usr/bin/copiados
	$(INSTALL) -D -m 0755 $(@D)/copiados-teste $(TARGET_DIR)/usr/bin/copiados-teste
	$(INSTALL) -D -m 0755 $(@D)/acentos-teste $(TARGET_DIR)/usr/bin/acentos-teste
	for f in $(BR2_EXTERNAL_AINOL_PATH)/package/brisa-texto/idiomas/*.txt; do \
		$(INSTALL) -D -m 0644 $$f $(TARGET_DIR)/usr/share/estacao/idiomas/$$(basename $$f .txt)/copiados.txt || exit 1; \
	done
	# ícone de cortina (24/12, docs/36 §10.3; gerado por scripts/icones-cortina.py)
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_AINOL_PATH)/package/brisa-texto/extra/cortina/copiados.png $(TARGET_DIR)/usr/share/estacao/cortina/copiados.png
endef
$(eval $(generic-package))
