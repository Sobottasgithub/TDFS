{
  description = "Tablo Distributed File System";

  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs?ref=nixos-unstable";

    ttp2 = {
      url = "github:Sobottasgithub/ttp2";
    };

    tud = {
      url = "github:Sobottasgithub/tud";
    };

    tablog = {
      url = "github:Sobottasgithub/tablog";
    };
  };

  outputs =
    {
      self,
      nixpkgs,
      tablog,
      ttp2,
      tud,
    }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs { inherit system; };

      version = "0.0.1";

      libtablog = tablog.packages.${system}.lib;
      libttp2 = ttp2.packages.${system}.lib;
      libtud = tud.packages.${system}.lib;

      commonDeps = with pkgs; [
        cmake
        makeWrapper
        makeBinaryWrapper
        gcc
        gnumake
        libtablog
        libttp2
        libtud
        readline
        arrow-cpp
        pugixml
        pkg-config
      ];

      mkTdfsPackage =
        {
          pname,
          buildTarget,
          enableLib ? false,
          enableNameServer ? false,
          enableCli ? false,
          enableComputeNode ? false,
          extraInputs ? [ ],
        }:
        pkgs.stdenv.mkDerivation {
          inherit pname version;
          src = ./.;

          buildInputs = commonDeps ++ extraInputs;

          configurePhase = ''
            cmake -B build -S $src \
              -DCMAKE_BUILD_TYPE=Release \
              -DDEF_LIB=${if enableLib then "ON" else "OFF"} \
              -DDEF_NAME_SERVER=${if enableNameServer then "ON" else "OFF"} \
              -DDEF_COMPUTE_NODE=${if enableComputeNode then "ON" else "OFF"} \
              -DDEF_CLI=${if enableCli then "ON" else "OFF"}
          '';

          buildPhase = ''
            cmake --build build \
              --target ${buildTarget} \
              -j$NIX_BUILD_CORES
          '';

          installPhase = ''
            cmake --install build --prefix=$out
            cp LICENSE $out/
          '';

          postFixup = ''
            ls -la $out/bin

            if [ -f "$out/bin/name-server" ]; then
              mkdir -p $out/bin/name/
              cp $src/NameServer/src/utils/config/default_config.xml $out/bin/name/default_config.xml
              wrapProgram "$out/bin/name-server" \
                --set TDFS_NAME_CONFIG_PATH "$out/bin/name/default_config.xml"
            fi

            if [ -f "$out/bin/compute-node" ]; then
              mkdir -p $out/bin/compute/
              cp $src/ComputeNode/src/utils/config/default_config.xml $out/bin/compute/default_config.xml
              wrapProgram "$out/bin/compute-node" \
                --set TDFS_COMPUTE_CONFIG_PATH "$out/bin/compute/default_config.xml"
            fi
          '';
        };

    in
    {
      packages.${system} =
        let
          lib = mkTdfsPackage {
            pname = "";
            buildTarget = "";
            enableLib = false;
          };
        in
        {
          inherit libtablog;

          name-server = mkTdfsPackage {
            pname = "name-server";
            buildTarget = "name-server";
            enableNameServer = true;
            extraInputs = [ ];
          };

          compute-node = mkTdfsPackage {
            pname = "compute-node";
            buildTarget = "compute-node";
            enableComputeNode = true;
            extraInputs = [ ];
          };

          cli = mkTdfsPackage {
            pname = "tdfs-cli";
            buildTarget = "tdfs-cli";
            enableCli = true;
            extraInputs = [ ];
          };

          default = self.packages.${system}.compute-node;
        };

      devShells.${system}.default = pkgs.mkShell {
        packages = commonDeps ++ [
          pkgs.bridge-utils
          pkgs.clang-tools

          pkgs.man-db
          pkgs.man-pages
          pkgs.man-pages-posix
          pkgs.stdman
        ];

        extraOutputsToInstall = [
          "man"
          "doc"
        ];

        shellHook = ''
          export MANPATH="${pkgs.man-pages}/share/man:${pkgs.man-pages-posix}/share/man:$MANPATH"
          git status
        '';
      };
    };
}
