// This file is part of LinPipe <http://github.com/ufal/linpipe/>.
//
// Copyright 2022-2026 Institute of Formal and Applied Linguistics, Faculty
// of Mathematics and Physics, Charles University in Prague, Czech Republic.
//
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at http://mozilla.org/MPL/2.0/.

%{
#include "version/version.h"
%}

%typemap(pytyping) Version, const Version& "Version";
/**
 A class representing a LinPipe Version.*/
class Version {
 public:
  %extend {
    /**
     Return the major version number.

     Returns:
       the major version number.*/
    unsigned major() const { return $self->major; }

    /**
     Return the minor version number.

     Returns:
       the minor version number.*/
    unsigned minor() const { return $self->minor; }

    /**
     Return the patch version number.

     Returns:
       the patch version number.*/
    unsigned patch() const { return $self->patch; }

    /**
     Return the prerelease label; empty for a release version, nonempty for a development version.

     Returns:
       the prerelease label; empty for a release version, nonempty for a development version.*/
    std::string prerelease() const { return $self->prerelease; }
  }

  /**
   Format a Version as a string.

   Returns:
     the current version formatted as string.*/
  std::string as_string() const;

  /**
   Returns the current version.

   Returns:
     a Version object representing the current version.*/
  static Version current();
};
