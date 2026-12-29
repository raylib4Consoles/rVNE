#create aux directories for custom raylib4Consoles
mkdir lib
mkdir include
#clone raylib4Consoles_6.0 branch pending updates xD sorry
git clone https://github.com/raylib4Consoles/raylib -b raylib4Consoles_6.0
#compile raylib
cd raylib/src
make
#copy library and includes to our base
cp libraylib.a ../../lib
cp raylib.h rlgl.h rcamera.h raymath.h ../../include
# ready to geneate rVNE
cd ../../rVNE
#clone required repositories 
git clone --recursive https://github.com/cimgui/cimgui.git
git clone https://github.com/raylib-extras/rlImGui
git clone --recursive https://github.com/cimgui/cimnodes_editor
# generate rVNE tool
make
