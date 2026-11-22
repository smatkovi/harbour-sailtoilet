Name:       harbour-sailtoilet
Summary:    Find public toilets nearby, from OpenStreetMap
# Must equal VERSION in harbour-sailtoilet.pro (tools/bump-version.sh).
Version:    1.8.12
Release:    1
License:    GPLv3
# Also the contact URL in the app's User-Agent (src/net/Endpoints.h);
# keep the two in step.
URL:        https://gitea.com/Linuxman/harbour-sailtoilet
Source0:    %{name}-%{version}.tar.bz2

# The only runtime dependency; everything else is platform Qt 5.
Requires:   sailfishsilica-qt5 >= 0.10.9

BuildRequires:  pkgconfig(sailfishapp) >= 1.0.2
BuildRequires:  pkgconfig(Qt5Core)
BuildRequires:  pkgconfig(Qt5Qml)
BuildRequires:  pkgconfig(Qt5Quick)
BuildRequires:  pkgconfig(Qt5Network)
BuildRequires:  pkgconfig(Qt5Sql)
BuildRequires:  pkgconfig(Qt5Positioning)
BuildRequires:  desktop-file-utils

%description
SailToilet finds public toilets near you using OpenStreetMap data, with
distance, bearing, opening hours, accessibility and fee information, an
offline cache of what you have already looked up, and a map.

Searches send a rectangle roughly one kilometre across around your position
to overpass-api.de -- never your exact position. There is no account, no
identifier and no telemetry. See the About page for the full data and
privacy statement.

Map data (c) OpenStreetMap contributors, available under the Open Database
Licence.

%prep
%setup -q -n %{name}-%{version}

%build
# The build fetches nothing from the network.
%qmake5
%make_build

%install
rm -rf %{buildroot}
%qmake5_install

%files
%defattr(-,root,root,-)
%{_bindir}/%{name}
%{_datadir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/*/apps/%{name}.png

# No %post/%postun scriptlets: the package only installs files.

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/%{name}.desktop

# No %changelog here: the SDK appends rpm/harbour-sailtoilet.changes at
# package time, and rpm rejects a second %changelog.
