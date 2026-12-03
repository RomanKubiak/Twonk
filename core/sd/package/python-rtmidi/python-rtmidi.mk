################################################################################
#
# python-rtmidi
#
################################################################################

# 1.4.9: the last release built with setuptools, its Cython output shipped in the sdist
# (1.5 moved to meson-python)
PYTHON_RTMIDI_VERSION = 1.4.9
PYTHON_RTMIDI_SOURCE = python-rtmidi-$(PYTHON_RTMIDI_VERSION).tar.gz
PYTHON_RTMIDI_SITE = https://files.pythonhosted.org/packages/source/p/python-rtmidi
PYTHON_RTMIDI_SETUP_TYPE = setuptools
PYTHON_RTMIDI_LICENSE = MIT
PYTHON_RTMIDI_LICENSE_FILES = LICENSE.txt
PYTHON_RTMIDI_DEPENDENCIES = alsa-lib

$(eval $(python-package))
