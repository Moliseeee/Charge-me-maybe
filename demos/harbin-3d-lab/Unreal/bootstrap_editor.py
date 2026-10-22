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
# Dedicated exhibition surface: keep the previous prototype material intact.
# Parameters are shared by buildings, station accents and the selection frame.
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/Materials/M_Studio'):
    surface=tools.create_asset('M_Studio','/Game/Materials',unreal.Material,unreal.MaterialFactoryNew())
    surface.set_editor_property('two_sided',True)
    surface.set_editor_property('used_with_instanced_static_meshes',True)
    tint=unreal.MaterialEditingLibrary.create_material_expression(surface,unreal.MaterialExpressionVectorParameter,-480,0)
    tint.set_editor_property('parameter_name','Tint')
    tint.set_editor_property('default_value',unreal.LinearColor(.18,.23,.30,1))
    unreal.MaterialEditingLibrary.connect_material_property(tint,'',unreal.MaterialProperty.MP_BASE_COLOR)
    for name,value,y,prop in [('Roughness',.62,120,unreal.MaterialProperty.MP_ROUGHNESS),('Metallic',.12,220,unreal.MaterialProperty.MP_METALLIC)]:
        param=unreal.MaterialEditingLibrary.create_material_expression(surface,unreal.MaterialExpressionScalarParameter,-480,y)
        param.set_editor_property('parameter_name',name)
        param.set_editor_property('default_value',value)
        unreal.MaterialEditingLibrary.connect_material_property(param,'',prop)
    glow=unreal.MaterialEditingLibrary.create_material_expression(surface,unreal.MaterialExpressionScalarParameter,-480,320)
    glow.set_editor_property('parameter_name','Glow')
    glow.set_editor_property('default_value',.18)
    multiply=unreal.MaterialEditingLibrary.create_material_expression(surface,unreal.MaterialExpressionMultiply,-160,300)
    unreal.MaterialEditingLibrary.connect_material_expressions(tint,'',multiply,'A')
    unreal.MaterialEditingLibrary.connect_material_expressions(glow,'',multiply,'B')
    unreal.MaterialEditingLibrary.connect_material_property(multiply,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.recompile_material(surface)
    unreal.EditorAssetLibrary.save_asset('/Game/Materials/M_Studio')
surface=unreal.EditorAssetLibrary.load_asset('/Game/Materials/M_Studio')
if not surface.get_editor_property('used_with_spline_meshes'):
    surface.set_editor_property('used_with_spline_meshes',True)
    unreal.MaterialEditingLibrary.recompile_material(surface)
    unreal.EditorAssetLibrary.save_asset('/Game/Materials/M_Studio')
# Station surfaces separate painted metal, glass and rubber from the city
# sandtable. Ground grain is world-space and remains separate from car paint.
for station_name,ground in [('M_Station',False),('M_StationGround',True)]:
    station_path='/Game/Materials/'+station_name
    if unreal.EditorAssetLibrary.does_asset_exist(station_path):
        continue
    station=tools.create_asset(station_name,'/Game/Materials',unreal.Material,unreal.MaterialFactoryNew())
    station.set_editor_property('two_sided',True)
    station.set_editor_property('used_with_instanced_static_meshes',True)
    station.set_editor_property('used_with_spline_meshes',True)
    tint=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionVectorParameter,-700,0)
    tint.set_editor_property('parameter_name','Tint')
    tint.set_editor_property('default_value',unreal.LinearColor(.25,.30,.35,1))
    base=tint
    if ground:
        position=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionWorldPosition,-1000,-320)
        noise=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionNoise,-780,-320)
        # Engine ENoiseFunction value 2 is Fast Gradient / 3D Texture.
        noise.set_editor_property('noise_function',unreal.NoiseFunction.cast(2))
        noise.set_editor_property('quality',1)
        noise.set_editor_property('levels',1)
        noise.set_editor_property('scale',.12)
        noise.set_editor_property('output_min',-.5)
        noise.set_editor_property('output_max',.5)
        unreal.MaterialEditingLibrary.connect_material_expressions(position,'',noise,'Position')
        amount=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionScalarParameter,-780,-160)
        amount.set_editor_property('parameter_name','GrainAmount')
        amount.set_editor_property('default_value',.35)
        strength=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionMultiply,-520,-240)
        unreal.MaterialEditingLibrary.connect_material_expressions(noise,'',strength,'A')
        unreal.MaterialEditingLibrary.connect_material_expressions(amount,'',strength,'B')
        variation=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionAdd,-300,-160)
        variation.set_editor_property('const_b',1.)
        unreal.MaterialEditingLibrary.connect_material_expressions(strength,'',variation,'A')
        base=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionMultiply,-80,0)
        unreal.MaterialEditingLibrary.connect_material_expressions(tint,'',base,'A')
        unreal.MaterialEditingLibrary.connect_material_expressions(variation,'',base,'B')
    unreal.MaterialEditingLibrary.connect_material_property(base,'',unreal.MaterialProperty.MP_BASE_COLOR)
    for name,value,y,prop in [('Roughness',.62,120,unreal.MaterialProperty.MP_ROUGHNESS),('Metallic',.10,220,unreal.MaterialProperty.MP_METALLIC)]:
        param=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionScalarParameter,-700,y)
        param.set_editor_property('parameter_name',name)
        param.set_editor_property('default_value',value)
        unreal.MaterialEditingLibrary.connect_material_property(param,'',prop)
    glow=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionScalarParameter,-700,320)
    glow.set_editor_property('parameter_name','Glow')
    glow.set_editor_property('default_value',.015)
    emissive=unreal.MaterialEditingLibrary.create_material_expression(station,unreal.MaterialExpressionMultiply,-260,280)
    unreal.MaterialEditingLibrary.connect_material_expressions(tint,'',emissive,'A')
    unreal.MaterialEditingLibrary.connect_material_expressions(glow,'',emissive,'B')
    unreal.MaterialEditingLibrary.connect_material_property(emissive,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.recompile_material(station)
    unreal.EditorAssetLibrary.save_asset(station_path)
unreal.EditorAssetLibrary.make_directory('/Game/Textures')
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/Textures/T_StationDaylight'):
    daylight=unreal.EditorAssetLibrary.load_asset('/Engine/MapTemplates/Sky/DaylightAmbientCubemap')
    tools.duplicate_asset('T_StationDaylight','/Game/Textures',daylight)
    unreal.EditorAssetLibrary.save_asset('/Game/Textures/T_StationDaylight')
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/Materials/M_InteriorText'):
    original=unreal.EditorAssetLibrary.load_asset('/Engine/EngineMaterials/DefaultTextMaterialOpaque')
    text_surface=tools.duplicate_asset('M_InteriorText','/Game/Materials',original)
    text_surface.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
    text_color=unreal.MaterialEditingLibrary.get_material_property_input_node(text_surface,unreal.MaterialProperty.MP_BASE_COLOR)
    if text_color:
        unreal.MaterialEditingLibrary.connect_material_property(text_color,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.recompile_material(text_surface)
    unreal.EditorAssetLibrary.save_asset('/Game/Materials/M_InteriorText')
# Smooth ground overlays for the interactive presentation (vertex colour/alpha).
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/Materials/M_PresentationField'):
    field=tools.create_asset('M_PresentationField','/Game/Materials',unreal.Material,unreal.MaterialFactoryNew())
    field.set_editor_property('two_sided',True)
    field.set_editor_property('blend_mode',unreal.BlendMode.BLEND_TRANSLUCENT)
    field.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
    vertex=unreal.MaterialEditingLibrary.create_material_expression(field,unreal.MaterialExpressionVertexColor,-400,0)
    strength=unreal.MaterialEditingLibrary.create_material_expression(field,unreal.MaterialExpressionScalarParameter,-400,160)
    strength.set_editor_property('parameter_name','Strength')
    strength.set_editor_property('default_value',1.)
    alpha=unreal.MaterialEditingLibrary.create_material_expression(field,unreal.MaterialExpressionMultiply,-100,140)
    unreal.MaterialEditingLibrary.connect_material_expressions(vertex,'A',alpha,'A')
    unreal.MaterialEditingLibrary.connect_material_expressions(strength,'',alpha,'B')
    unreal.MaterialEditingLibrary.connect_material_property(vertex,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.connect_material_property(alpha,'',unreal.MaterialProperty.MP_OPACITY)
    unreal.MaterialEditingLibrary.recompile_material(field)
    unreal.EditorAssetLibrary.save_asset('/Game/Materials/M_PresentationField')
field=unreal.EditorAssetLibrary.load_asset('/Game/Materials/M_PresentationField')
if not unreal.MaterialEditingLibrary.get_material_property_input_node(field,unreal.MaterialProperty.MP_EMISSIVE_COLOR):
    vertex=unreal.MaterialEditingLibrary.create_material_expression(field,unreal.MaterialExpressionVertexColor,-400,-120)
    assert unreal.MaterialEditingLibrary.connect_material_property(vertex,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.recompile_material(field)
    unreal.EditorAssetLibrary.save_asset('/Game/Materials/M_PresentationField')
unreal.EditorAssetLibrary.make_directory('/Game/Maps')
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/Maps/Harbin'):
    editor=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    editor.new_level('/Game/Maps/Harbin')
    editor.save_current_level()
unreal.log('Harbin content bootstrap complete. Runtime does not use editor Python.')
unreal.SystemLibrary.quit_editor()
