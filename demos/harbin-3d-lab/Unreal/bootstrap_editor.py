"""Editor-only content creation. Run after the C++ editor target builds.

UnrealEditor.exe HarbinCharge.uproject -ExecutePythonScript=.../bootstrap_editor.py
The packaged application uses native C++ and a separate Python executable.
"""
import unreal
tools=unreal.AssetToolsHelpers.get_asset_tools()
unreal.EditorAssetLibrary.make_directory('/Game/Materials')
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/Materials/M_Lab'):
    material=tools.create_asset('M_Lab','/Game/Materials',unreal.Material,unreal.MaterialFactoryNew())
    material.set_editor_property('two_sided',True)
    color=unreal.MaterialEditingLibrary.create_material_expression(material,unreal.MaterialExpressionVectorParameter,-300,0)
    color.set_editor_property('parameter_name','Tint')
    color.set_editor_property('default_value',unreal.LinearColor(.7,.75,.8,1))
    unreal.MaterialEditingLibrary.connect_material_property(color,'',unreal.MaterialProperty.MP_BASE_COLOR)
    rough=unreal.MaterialEditingLibrary.create_material_expression(material,unreal.MaterialExpressionConstant,-300,120)
    rough.set_editor_property('r',.7)
    unreal.MaterialEditingLibrary.connect_material_property(rough,'',unreal.MaterialProperty.MP_ROUGHNESS)
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_asset('/Game/Materials/M_Lab')
# Runtime-created road/traffic instances need this shader permutation in cooked builds.
material=unreal.EditorAssetLibrary.load_asset('/Game/Materials/M_Lab')
material.set_editor_property('used_with_instanced_static_meshes',True)
if not unreal.MaterialEditingLibrary.get_material_property_input_node(material,unreal.MaterialProperty.MP_EMISSIVE_COLOR):
    # A low, colour-matched fill keeps the untextured sandtable readable in shadow.
    color=unreal.MaterialEditingLibrary.get_material_property_input_node(material,unreal.MaterialProperty.MP_BASE_COLOR)
    fill=unreal.MaterialEditingLibrary.create_material_expression(material,unreal.MaterialExpressionMultiply,-120,240)
    fill.set_editor_property('const_b',.12)
    unreal.MaterialEditingLibrary.connect_material_expressions(color,'',fill,'A')
    unreal.MaterialEditingLibrary.connect_material_property(fill,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
unreal.MaterialEditingLibrary.recompile_material(material)
unreal.EditorAssetLibrary.save_asset('/Game/Materials/M_Lab')
unreal.EditorAssetLibrary.make_directory('/Game/Maps')
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/Maps/Harbin'):
    editor=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    editor.new_level('/Game/Maps/Harbin')
    editor.save_current_level()
unreal.log('Harbin content bootstrap complete. Runtime does not use editor Python.')
unreal.SystemLibrary.quit_editor()
