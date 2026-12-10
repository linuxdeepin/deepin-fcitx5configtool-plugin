%global _enable_debug_package 0
%global debug_package %{nil}
%global __os_install_post /usr/lib/rpm/brp-compress %{nil}

Name:		deepin-fcitx5configtool-plugin
Summary:		Fcitx5 configuration tool plugin for DDE Control Center
Version:		0.1.17
Release:		1%{?dist}
License:		GPL-3.0-or-later
URL:			https://github.com/linuxdeepin/deepin-fcitx5configtool-plugin
Source0:		%{name}-%{version}.tar.xz
Requires:		%{_libexecdir}/fcitx5-qt6-gui-wrapper

BuildRequires:		gcc-c++
BuildRequires:		cmake
BuildRequires:		pkgconfig
BuildRequires:		pango-devel
BuildRequires:		dbus-devel
BuildRequires:		qt6-qtbase-devel
BuildRequires:		qt6-qttools-devel
BuildRequires:		qt6-qtdeclarative-devel
BuildRequires:		qt6-qt5compat-devel
BuildRequires:		qt6-qtsvg-devel
BuildRequires:		libdtk6core-devel
BuildRequires:		libdtk6gui-devel
BuildRequires:		libdtk6widget-devel
BuildRequires:		dde-control-center-devel
BuildRequires:		fcitx5-devel
BuildRequires:		fcitx5-qt6-devel
BuildRequires:		libicu-devel
BuildRequires:		libpolkit-qt6-1-devel
BuildRequires:		libudev-devel

%description
Deepin Fcitx5 Configtool Plugin is a DDE Control Center plugin for
configuring Fcitx5 input method framework. It provides input method
management, keyboard layout configuration, global options, and addon
management through DCC QML pages and Fcitx5 D-Bus interfaces.

%package data
Summary:		Configuration data and translations for %{name}
BuildArch:		noarch
Requires:		fcitx5
Requires:		qt6-qtdeclarative

%description data
The %{name}-data package provides configuration data and multilingual
translations for the Fcitx5 configuration tool plugin.

%prep

%setup -q

%build
mkdir -p build
pushd build
%cmake .. \
    -DCMAKE_SAFETYTEST_ARG="CMAKE_SAFETYTEST_ARG_OFF" \
    -DENABLE_KCM=Off \
    -DCMAKE_BUILD_TYPE=Release
popd
make %{?_smp_mflags} -C build

%install
%make_install INSTALL="install -p" -C build

%post

%postun

%files
%doc README.md
%license LICENSES/*
%{_exec_prefix}/*
/lib/*

%exclude %{_sysconfdir}/*
