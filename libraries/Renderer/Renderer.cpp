#include "Renderer.h"
#include "ShaderLoader.h"
#include "Vector4D.h"
#include "SDL3/SDL_init.h"
#include "GL/glew.h"
#include "Camera.h"
#include "quad.h"
#include "Matrix3D.h"
#include "Matrix4D.h"
#include <cstddef>

#define STB_IMAGE_IMPLEMENTATION


#include <assert.h>
#include <cfloat>

#include "Transformations.h"
#include "Trigonometry.h"


#include "math_ops.h"
#include "Plane.h"
#include "queue_container.h"
#include "vector_container.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>

#include "AssetLoader.h"


Camera *SceneCamera = nullptr;
SDL_Window *window{};
SDL_GLContext open_gl_context{};

static unsigned int world_geometry_program;
static unsigned int world_unshaded_geometry_program;
static unsigned int world_geometry_program_cross_textures;
static unsigned int world_geometry_program_skeletal_models;




static unsigned int cursor_program;
static unsigned int DEBUG_contour_program;
GLuint DEBUG_contour_vao=-1;
GLuint DEBUG_contour_vbo=-1;
size_t line_count = 0;

static unsigned int DEBUG_point_program;
GLuint DEBUG_point_vao=-1;
GLuint DEBUG_point_vbo=-1;
GLuint DEBUG_density_vbo=-1;
size_t point_count = 0;

GLuint DEBUG_grid_vao=-1;
GLuint DEBUG_grid_vbo=-1;
size_t grid_count = 0;

static unsigned int DEBUG_brush_cursor_program;
GLuint DEBUG_brush_cursor_vao=-1;
GLuint DEBUG_brush_cursor_vbo=-1;
size_t cursor_point_count = 0;
Vector3D cursor_translation_from_origin{};

static unsigned int DEBUG_contour3D_program;
GLuint DEBUG_contour3D_vao=-1;
GLuint DEBUG_contour3D_vbe=-1;
GLuint DEBUG_contour3D_vbo=-1;
size_t triangle_count_3d_contour=0;


static void DEBUG_Draw_All_The_Stuff();

struct screen {
    unsigned int screen_texture_program{0};
    int Width{};
    int Height{};

    GLuint VAO{0};
    GLuint VBO{0};
    GLuint VBE{0};
    int IndexCount{0};

    int Samples{0};

    // shadow pass
    // TODO this should be refactored and move to directional lights
    // TODO this should be done once we are done with cascaded shadow map
    unsigned int shadow_map_program;
    GLuint buffer_shadow_map{0};
    GLuint texture_shadow_map{0};
    const int shadow_map_size = 1024;
    int texture_shadow_map_depthMap_Width{shadow_map_size};
    int texture_shadow_map_Height{shadow_map_size};

    // anti alias pass 
    GLuint buffer_multisampling{0};
    GLuint texture_multisampling{0};

    // final pass buffer
    GLuint buffer_screen{0};
    GLuint texture_screen{0};
    GLuint texture_render_buffer_object{0};
    int screen_texture_Width{};
    int screen_texture_Height{};
};

static screen Screen_Texture{};

static unsigned int ViewMatricesBlock;
static unsigned int Point_Lights_Block;
static unsigned int Directional_Lights_Block;
static unsigned int Spot_Lights_Block;

static unsigned int ViewMatrices_binding_point = 0;
static unsigned int Point_Lights_binding_point = 1;
static unsigned int Directional_Lights_binding_point = 2;
static unsigned int Spot_Lights_binding_point = 3;

static unsigned int defaultTexture;
static unsigned int defaultEmissionTexture;

enum class DrawCommandType {
    None = 0,
    Mesh,
    Static_Model,
    Skeletal_Model,
    Mesh_Unshaded
};

struct DrawCommand {
    DrawCommandType Type{};
    int Draw_Entity_Id;
    ::Transform Transform{};
    ::Material Material{};
    Vector3D Color{};
};

enum class TextureType {
    RGB,
    RGB_ALPHA,
    SRGB,
    SRGB_ALPHA
};

struct Texture {
    int id{};
    int width{};
    int height{};
    TextureType loaded_texture_type{};
    TextureType stored_texture_storage{};
    const unsigned char *bytes{};
    const char *path{};
    TextureWrapMode WrapMode_S{};
    TextureWrapMode WrapMode_T{};

    GLuint texture_id{};
};

static unsigned int cursor_vao;
static unsigned int cursor_vbo;

struct Mesh {
    int id{};
    float *vertices{nullptr};
    size_t vertice_count{0};

    uint32_t *indices{nullptr};
    size_t index_count{0};

    VertexBoneData *BoneDataPerVertice{nullptr};
    size_t bone_data_per_vertice_count{0};

    GLuint VAO{0};
    GLuint VBO{0};

    // buffer where we upload BoneDataPerVertice data
    GLuint VBO_Skeletal{0};
    GLuint VBE{0};
    uint32_t diffuse_texture_id{static_cast<uint32_t>(-1)};
    uint32_t specular_texture_id{static_cast<uint32_t>(-1)};
    uint32_t emission_texture_id{static_cast<uint32_t>(-1)};

    unsigned int program_id{0};
};

// use to store the hierarchy transformation data per frame
// so we can do our cpu side skinning
struct Hierarchy_Transform {
    Matrix4D *node_transformation_matrices;
    Vector3D *Positions;
    Vector3D *Scalings;
    Quaternion *Rotations;
    size_t count_nodes;
};

struct Model {
    int *mesh_ids;
    size_t mesh_count;

    BoneInfo *BoneMatrices{};
    size_t bone_matrices_count{};

    hierarchy_model_node *node_hierarchy{};
    size_t node_hierarchy_count{};

    Hierarchy_Transform node_transformation_data;

    cstr_uint32_t_hashmap *Bone_name_to_index_map{};
    Matrix4D GlobalInverseTransform{};

    // finalized bone transformations per bone
    // this is what we upload on the GPU
    Matrix4D *BoneTransformations{nullptr};
    size_t BoneTransformationsCount{};

    // animation data (if any)
    Animation *Animations{nullptr};
    size_t animation_count;

    //use to specify an animation name to an index to animations
    cstr_uint32_t_hashmap *animation_name_to_index_map{};

    //each mesh has gets its own slice
    // the owning model points to the first slice so we can free it
    VertexBoneData *BoneDataPerVerticeOwningSlice{nullptr};


    // animation ticks
    // TODO this will def move out soon once we get to many entities having their own similar model
    double anim_time_ticks{0};
};


struct {
    float FOV;
    float Z_near;
    float Z_far;
    float aspect_ratio;
} ProjectionParams;


constexpr int MAX_POINT_LIGHTS = 4;

constexpr int MAX_DIRECTIONAL_LIGHTS = 1;

constexpr int MAX_SPOT_LIGHTS = 4;

struct Point_Lights {
    alignas(16) int num_of_light{0};
    PointLight Lights[MAX_POINT_LIGHTS]{};
};


constexpr int SHADOW_CASCADE_COUNT = 4;

typedef struct frustum_splits {
    float near;
    float far;
    Vector3D camera_space_corners[8];
    float shadow_map_size_d;
    float physica_texel_size_t;

    Vector3D camera_pos_light_space;
    float bounding_box_z_min;
    float bounding_box_z_max;
} frustum_split;

typedef struct cascade_mapping_data {
    Matrix4D world_space_to_0th_cascade_texture_space;
    Plane frustum_front_plane_world_space[3];
    Vector3D scales[3];
    Vector3D offsets[3];
} data_for_cascade_mapping;


static frustum_split frustum_splits[SHADOW_CASCADE_COUNT]{};
static data_for_cascade_mapping cascade_mapping{};


struct Directional_Lights {
    alignas(16) int num_of_light{0};
    DirectionalLight Lights[MAX_DIRECTIONAL_LIGHTS]{};
    Matrix4D MVP_Matrix_per_cascade[MAX_DIRECTIONAL_LIGHTS * SHADOW_CASCADE_COUNT]{};
};

struct Directional_Light_Matrices {
    Matrix4D Light_Space_Matrix[MAX_DIRECTIONAL_LIGHTS]{};
    Matrix4D Light_Space_Matrix_Inverse[MAX_DIRECTIONAL_LIGHTS]{};
};

struct Spot_Lights {
    alignas(16) int num_of_light{0};
    SpotLight Lights[MAX_SPOT_LIGHTS]{};
};

static Point_Lights Point_Lights{};
static Directional_Lights Directional_Lights{};
static Directional_Light_Matrices Directional_Lights_Matrices{};
static Spot_Lights Spot_Lights{};


VECTOR_IMPLEMENTATION_STATIC(Mesh);
VECTOR_IMPLEMENTATION_STATIC(Model);
VECTOR_IMPLEMENTATION_STATIC(Texture);

// TODO we can probably move those to a common container header
VECTOR_IMPLEMENTATION_STATIC(uint32_t);
VECTOR_IMPLEMENTATION_STATIC(size_t);
VECTOR_IMPLEMENTATION_STATIC(float);


VECTOR_IMPLEMENTATION_STATIC(DrawCommand);

static Vector_Model *Models = Vector_Model_Create(100);
// sub batch that carries all the indices of models that are skeletal
static Vector_size_t *skeletal_model_indices = Vector_size_t_Create(100);
static Vector_Mesh *Meshes = Vector_Mesh_Create(100);
static Vector_Mesh *UnshadedMeshes = Vector_Mesh_Create(100);
static Vector_Texture *Textures = Vector_Texture_Create(100);
static Vector_DrawCommand *DrawCommands = Vector_DrawCommand_Create(1000);

static void SendLightUBOsToTheGPU();

static void SendGeometryDataToTheGPU();

static void SendUnshadedGeometryDataToTheGPU();

static void SendTextureDataToTheGPU();

static void SendScreenTextureDataToTheGPU();

static void Draw(
    unsigned int program_to_use,
    const Mesh &mesh,
    const Transform &transform,
    Vector3D color,
    Material material
);


static void Draw_Mesh_Unshaded(int mesh_id, const Transform &transform, Vector3D color);

static Matrix4D rotation_by_vector_matrix4D(const Vector3D &v_comps_in_radians);

static Matrix4D calculate_model_matrix_from_transform(const Transform &transform);

static Matrix3D calculate_matrix3d_for_normals_from_model_matrix(const Matrix4D &model_matrix);

static void OpenGLGlobalSetup();

static void Draw_Without_Anti_Aliasing();

static void Draw_With_Anti_Aliasing();

static void ExecuteDrawCommands();

static void Draw_To_Screen_Texture();

static void Initialize_Cursor(int game_resolution_width, int game_resolution_height);

static float normalize_coord(float value, float max);

static void Draw_Cursor();

static void Render_Draw_Commands_To_Shadow_Depth_Buffer(int cascade_index);

static void Set_Resolution_Params(int new_screen_width, int new_screen_height);

static void Set_Camera_Params();

static int Calculate_Light_Space_Matrix_Index(int cascade_index, int directional_light_index);

static void Upload_Directional_Light_Data_To_GPU();

static void Calculate_Directional_Light_MVP_Matrix(int light_index);

static void CalculateCascadeFrontPlanes(const Matrix4D &camera_matrix);

static int RegisterTextureFromData(const TextureData &texture_data, Texture_Parameters parameters = {});

static void Initialize_frustum_partitions(float z_near, float z_far) {
    // we can also try 0.5

    for (int i = 0; i < SHADOW_CASCADE_COUNT; ++i) {
        constexpr float lambda = 0.9f;
        // Standard cascade split (log + uniform)
        float log_split = z_near * powf(z_far / z_near, (i + 1.0f) / SHADOW_CASCADE_COUNT);
        float uniform_split = z_near + (z_far - z_near) * ((i + 1.0f) / SHADOW_CASCADE_COUNT);
        float split_far = lambda * log_split + (1.0f - lambda) * uniform_split;

        // First cascade starts at 0
        float split_near = i == 0 ? 0.0f : frustum_splits[i - 1].far;

        // Optional overlap (skip for first cascade)
        constexpr float overlap = 0.1f;
        float overlap_amount = i == 0 ? 0.0f : overlap * (frustum_splits[i - 1].far - frustum_splits[i - 1].near);

        frustum_splits[i] = {split_near - overlap_amount, split_far};

        printf("%d-partition in space [%f, %f]\n", i, frustum_splits[i].near, frustum_splits[i].far);
    }

    // Print final partitions
    for (int i = 0; i < SHADOW_CASCADE_COUNT; ++i) {
        const frustum_split f = frustum_splits[i];
        printf("%d-partition in space [%f, %f]\n", i, f.near, f.far);
    }
}


void OpenGLGlobalSetup() {
    world_geometry_program = InitializeProgram("program_for_regular_textures");
    world_geometry_program_cross_textures = InitializeProgram("program_for_transparent_cross_textures");
    world_unshaded_geometry_program = InitializeProgram("program_for_unshaded_textures");
    world_geometry_program_skeletal_models = InitializeProgram("program_for_skeletal_models");
    //we can do that since our code just passes the data
    // what changes is how the vao interprets the buffer
    DEBUG_contour_program=DEBUG_contour3D_program= InitializeProgram("program_for_contours");
    DEBUG_point_program= InitializeProgram("program_for_points");
    DEBUG_brush_cursor_program= InitializeProgram("brush_program");

    Screen_Texture.screen_texture_program = InitializeProgram("program_for_screen_texture");
    Screen_Texture.shadow_map_program = InitializeProgram("program_for_shadow_map");

    constexpr unsigned char whitePixel[4] = {255, 255, 255, 255};

    glGenTextures(1, &defaultTexture);
    glBindTexture(GL_TEXTURE_2D, defaultTexture);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);

    constexpr unsigned char blackPixels[4] = {0, 0, 0, 0};
    glGenTextures(1, &defaultEmissionTexture);
    glBindTexture(GL_TEXTURE_2D, defaultEmissionTexture);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, blackPixels);

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    // set the clear value for the depth buffer to the value associated with the "furthest" object(it's 0 due to reverse z mapping)
    glClearDepth(0.0f);
    // set the clear value for the stencil buffer
    glClearStencil(0);
}

void Renderer_Init(const int screen_width,
                   const int screen_height,
                   const float fov,
                   const float z_near,
                   const float z_far,
                   const int anti_aliasing_samples
) {
    // Initialize SDL
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "%s\n", SDL_GetError());
    }

    ProjectionParams.FOV = fov;
    ProjectionParams.Z_near = z_near;
    ProjectionParams.Z_far = z_far;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);

    // use this when you want to debug opengl
    //SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);


    Screen_Texture.Samples = anti_aliasing_samples;

    if (Screen_Texture.Samples > 0) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, Screen_Texture.Samples);
    }

    // add a stencil buffer
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    SceneCamera = new Camera{};


    auto display_properties = SDL_GetCurrentDisplayMode(1);

    const int width = display_properties->w;
    const int height = display_properties->h;

    // Create window
    window = SDL_CreateWindow("Hello World - VAO and VBO", width, height,SDL_WINDOW_OPENGL | SDL_WINDOW_BORDERLESS);

    if (!window) {
        fprintf(stderr, "Failed to create SDL window. Error: %s\n", SDL_GetError());
        SDL_Quit();
    }

    open_gl_context = SDL_GL_CreateContext(window);

    if (!open_gl_context) {
        fprintf(stderr, "Failed to create OpenGL context. Error: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
    }


    // Enable VSync
    SDL_GL_SetSwapInterval(1);

    if (const GLenum err = glewInit(); err != GLEW_OK) {
        fprintf(stderr, "glewInitFailed: %s\n", reinterpret_cast<const char *>(glewGetErrorString(err)));

        SDL_GL_DestroyContext(open_gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }

    // glEnable(GL_DEBUG_OUTPUT);
    // glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS); // callback on the same thread, easier to debug
    // glDebugMessageCallback([](GLenum source, GLenum type, GLuint id, GLenum severity,
    //                           GLsizei length, const GLchar *message, const void *userParam) {
    //     if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return; // ignore noise
    //     fprintf(stderr, "[GL] %s\n", message);
    // }, nullptr);
    //
    // glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    glFrontFace(GL_CCW);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    // we should map values that are further away to the lower part of [0,1] for better precision
    // this is because [0,1/2] has better precision from [1/2,1] due to the nature of floating point numbers
    // in practice -> higher values => closer to the camera
    glDepthFunc(GL_GEQUAL);
    glDepthRange(0.0f, 1.0f);

    // open gl should expect depth values from [0,1]
    // for the above depth mapping to work properly on the projection level
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);

    // enable stencil test just for completion's sake
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilMask(0x00);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);

    // some plain old blending
    // the caller should take care of the ordering
    // we will definitely fix this later when we add batching
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);


    OpenGLGlobalSetup();
    Initialize_Cursor(screen_width, screen_height);

    // UBO setup part 1 : bind the buffers. bind them to the proper binding point. fill them with nothing
    glGenBuffers(1, &ViewMatricesBlock);
    glBindBuffer(GL_UNIFORM_BUFFER, ViewMatricesBlock);
    glBufferData(GL_UNIFORM_BUFFER, 2 * sizeof(Matrix4D), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, ViewMatrices_binding_point, ViewMatricesBlock);

    glGenBuffers(1, &Point_Lights_Block);
    glBindBuffer(GL_UNIFORM_BUFFER, Point_Lights_Block);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(Point_Lights), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, Point_Lights_binding_point, Point_Lights_Block);

    glGenBuffers(1, &Directional_Lights_Block);
    glBindBuffer(GL_UNIFORM_BUFFER, Directional_Lights_Block);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(Directional_Lights), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, Directional_Lights_binding_point, Directional_Lights_Block);

    glGenBuffers(1, &Spot_Lights_Block);
    glBindBuffer(GL_UNIFORM_BUFFER, Spot_Lights_Block);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(Spot_Lights), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, Spot_Lights_binding_point, Spot_Lights_Block);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);


    unsigned int programs_to_initialize[]{
        world_geometry_program,
        world_geometry_program_cross_textures,
        world_geometry_program_skeletal_models,
        world_unshaded_geometry_program,
        Screen_Texture.shadow_map_program,
        DEBUG_contour_program,
        DEBUG_point_program,
        DEBUG_brush_cursor_program
    };


    // UBO setup part 2 : bind the buffers we made at to their specific binding point. do this PER SHADER.
    for (const auto &program_to_initialize: programs_to_initialize) {
        const unsigned int ViewMatrices_Index = glGetUniformBlockIndex(program_to_initialize, "ViewMatrices");
        const unsigned int Point_Lights_Index = glGetUniformBlockIndex(program_to_initialize, "Point_Lights");
        const unsigned int Directional_Lights_Index = glGetUniformBlockIndex(program_to_initialize, "Directional_Lights");
        const unsigned int Spot_Lights_Index = glGetUniformBlockIndex(program_to_initialize, "Spot_Lights");

        //bind it to the buffer we made at a specific binding point
        // in the geometry program, our uniform that map to a UBO  can be found at global binding pointViewMatrices_binding_point
        // in practice this mean the first call of this actually creates that association at the index
        if (ViewMatrices_Index != GL_INVALID_INDEX) {
            glUniformBlockBinding(program_to_initialize, ViewMatrices_Index, ViewMatrices_binding_point);
        }
        if (Point_Lights_Index != GL_INVALID_INDEX) {
            glUniformBlockBinding(program_to_initialize, Point_Lights_Index, Point_Lights_binding_point);
        }
        if (Directional_Lights_Index != GL_INVALID_INDEX) {
            glUniformBlockBinding(program_to_initialize, Directional_Lights_Index, Directional_Lights_binding_point);
        }
        if (Spot_Lights_Index != GL_INVALID_INDEX) {
            glUniformBlockBinding(program_to_initialize, Spot_Lights_Index, Spot_Lights_binding_point);
        }
    }

    Initialize_frustum_partitions(z_near, z_far);
    Set_Resolution_Params(width, height);
    Set_Camera_Params();

    // set the internal buffer width
    Screen_Texture.screen_texture_Width = screen_width;
    Screen_Texture.screen_texture_Height = screen_height;

    // create and bind the frame buffer
    glGenFramebuffers(1, &Screen_Texture.buffer_screen);

    if (Screen_Texture.Samples > 0) {
        // setup for the anti alias buffer
        // it should be using both a

        // generate the multisampling buffer
        glGenFramebuffers(1, &Screen_Texture.buffer_multisampling);
        glBindFramebuffer(GL_FRAMEBUFFER, Screen_Texture.buffer_multisampling);

        glGenTextures(1, &Screen_Texture.texture_multisampling);
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, Screen_Texture.texture_multisampling);
        glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, Screen_Texture.Samples, GL_RGB16F,
                                Screen_Texture.screen_texture_Width, Screen_Texture.screen_texture_Height, GL_TRUE
        );
        glBindTexture(GL_TEXTURE_2D, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, Screen_Texture.texture_multisampling, 0);

        glGenRenderbuffers(1, &Screen_Texture.texture_render_buffer_object);
        glBindRenderbuffer(GL_RENDERBUFFER, Screen_Texture.texture_render_buffer_object);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, Screen_Texture.Samples, GL_DEPTH24_STENCIL8, Screen_Texture.screen_texture_Width,
                                         Screen_Texture.screen_texture_Height);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, Screen_Texture.texture_render_buffer_object);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            fprintf(stderr, "ERROR::FRAMEBUFFER:: Framebuffer is not complete!\n");
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            exit(1);
        }

        // now we need to setup the screen buffer
        // since the anti-alias buffer already does the depth and stencil test we are free to just use it as a color attachment and call it a day
        glBindFramebuffer(GL_FRAMEBUFFER, Screen_Texture.buffer_screen);


        // simple screen texture with no samples
        glGenTextures(1, &Screen_Texture.texture_screen);
        glBindTexture(GL_TEXTURE_2D, Screen_Texture.texture_screen);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, Screen_Texture.screen_texture_Width, Screen_Texture.screen_texture_Height, 0,GL_RGB,GL_UNSIGNED_BYTE,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, 0);

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Screen_Texture.texture_screen, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            fprintf(stderr, "ERROR::FRAMEBUFFER:: Framebuffer is not complete!\n");
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            exit(1);
        }
    } else {
        // simple screen texture with no samples
        glBindFramebuffer(GL_FRAMEBUFFER, Screen_Texture.buffer_screen);
        glGenTextures(1, &Screen_Texture.texture_screen);
        glBindTexture(GL_TEXTURE_2D, Screen_Texture.texture_screen);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, Screen_Texture.screen_texture_Width, Screen_Texture.screen_texture_Height, 0,GL_RGB,GL_UNSIGNED_BYTE,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, 0);

        //attach it to the currently bound framebuffer object
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Screen_Texture.texture_screen, 0);

        // generate a renderbuffer object object for which we only do write ops
        // this is done for depth and stencil testing
        glGenRenderbuffers(1, &Screen_Texture.texture_render_buffer_object);
        glBindRenderbuffer(GL_RENDERBUFFER, Screen_Texture.texture_render_buffer_object);
        glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8, Screen_Texture.screen_texture_Width, Screen_Texture.screen_texture_Height);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, Screen_Texture.texture_render_buffer_object);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            fprintf(stderr, "ERROR::FRAMEBUFFER:: Framebuffer is not complete!\n");
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            exit(1);
        }
    }

    // START for each light we should be generating a new fbo START
    // this implies that we need to move this out of init
    // TODO get to it after we are done with shadow maps

    // we can safely assume we always generate a shadow buffer( for now)
    glGenFramebuffers(1, &Screen_Texture.buffer_shadow_map);
    // our depth map is 1024 * 1024 resolution


    glGenTextures(1, &Screen_Texture.texture_shadow_map);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Screen_Texture.texture_shadow_map);

    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F,
                 Screen_Texture.texture_shadow_map_depthMap_Width, Screen_Texture.texture_shadow_map_Height, SHADOW_CASCADE_COUNT,
                 0,GL_DEPTH_COMPONENT, GL_FLOAT, nullptr
    );
    // this could work with both linear and nearest depending on the shadow styel
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderColor[] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

    // hardware comparison depth
    // since all things are in the same space we dont have to worry too much
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LESS);

    // attach this to buffer
    glBindFramebuffer(GL_FRAMEBUFFER, Screen_Texture.buffer_shadow_map);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    // attach once and check if we are fine
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, Screen_Texture.texture_shadow_map, 0, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "ERROR::FRAMEBUFFER:: Framebuffer is not complete!\n");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        exit(1);
    }

    // END for each light we should be generating a new fbo END

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer_FrameStart() {
    Vector_DrawCommand_Clear(DrawCommands);
}

int Renderer_RegisterPrimitiveMeshData(
    const float *vertices,
    const size_t vertice_count,
    const uint32_t *indices,
    const size_t index_count
) {
    const int currentId = Vector_Mesh_Length(Meshes);

    Mesh m{};

    m.indices = (uint32_t *) malloc(index_count * sizeof(uint32_t));
    memcpy(m.indices, indices, sizeof(uint32_t) * index_count);

    m.index_count = index_count;

    // the idea is to add a bunch of UVs at the end
    const size_t actual_vertex_count = vertice_count / 3;
    constexpr size_t float_per_vertex = 8;
    const size_t totalFloats = actual_vertex_count * float_per_vertex;

    m.vertices = (float *) malloc(totalFloats * sizeof(float));
    m.vertice_count = totalFloats;
    m.diffuse_texture_id = m.specular_texture_id = m.emission_texture_id = -1;


    // sets uvs and vertices
    for (size_t v = 0; v < actual_vertex_count; ++v) {
        m.vertices[v * float_per_vertex + 0] = vertices[v * 3 + 0];
        m.vertices[v * float_per_vertex + 1] = vertices[v * 3 + 1];
        m.vertices[v * float_per_vertex + 2] = vertices[v * 3 + 2];

        // no normals for the wicked
        m.vertices[v * float_per_vertex + 3] = 0;
        m.vertices[v * float_per_vertex + 4] = 0;
        m.vertices[v * float_per_vertex + 5] = 0;

        m.vertices[v * float_per_vertex + 6] = 1;
        m.vertices[v * float_per_vertex + 7] = 1;
    }

    // accumulate normals
    constexpr int vertices_per_triangle = 3;
    const size_t total_triangles = index_count / vertices_per_triangle;
    for (size_t v = 0; v < total_triangles; ++v) {
        // we got the 3 indices
        const int index0 = m.indices[v * vertices_per_triangle + 0];
        const int index1 = m.indices[v * vertices_per_triangle + 1];
        const int index2 = m.indices[v * vertices_per_triangle + 2];

        Vector3D v0 = {
            m.vertices[index0 * float_per_vertex + 0],
            m.vertices[index0 * float_per_vertex + 1],
            m.vertices[index0 * float_per_vertex + 2]
        };

        Vector3D v1 = {
            m.vertices[index1 * float_per_vertex + 0],
            m.vertices[index1 * float_per_vertex + 1],
            m.vertices[index1 * float_per_vertex + 2]
        };

        Vector3D v2 = {
            m.vertices[index2 * float_per_vertex + 0],
            m.vertices[index2 * float_per_vertex + 1],
            m.vertices[index2 * float_per_vertex + 2]
        };

        Vector3D vector1 = v1 - v0;
        Vector3D vector2 = v2 - v0;
        const Vector3D normal = cross(vector1, vector2);

        m.vertices[index0 * float_per_vertex + 3] += normal.x;
        m.vertices[index0 * float_per_vertex + 4] += normal.y;
        m.vertices[index0 * float_per_vertex + 5] += normal.z;

        m.vertices[index1 * float_per_vertex + 3] += normal.x;
        m.vertices[index1 * float_per_vertex + 4] += normal.y;
        m.vertices[index1 * float_per_vertex + 5] += normal.z;

        m.vertices[index2 * float_per_vertex + 3] += normal.x;
        m.vertices[index2 * float_per_vertex + 4] += normal.y;
        m.vertices[index2 * float_per_vertex + 5] += normal.z;
    }

    for (size_t v = 0; v < actual_vertex_count; ++v) {
        Vector3D normal{
            m.vertices[v * float_per_vertex + 3],
            m.vertices[v * float_per_vertex + 4],
            m.vertices[v * float_per_vertex + 5]
        };

        normal = normalize(normal);

        m.vertices[v * float_per_vertex + 3] = normal.x;
        m.vertices[v * float_per_vertex + 4] = normal.y;
        m.vertices[v * float_per_vertex + 5] = normal.z;
    }

    m.program_id = world_geometry_program;

    Vector_Mesh_Add(Meshes, m);

    return currentId;
}

int Renderer_RegisterUnshadedTexture(
    const float *vertices,
    const size_t vertice_count,
    const uint32_t *indices,
    const size_t index_count
) {
    const int currentId = Vector_Mesh_Length(UnshadedMeshes);

    Mesh m{};

    m.indices = (uint32_t *) malloc(index_count * sizeof(uint32_t));
    memcpy(m.indices, indices, index_count * sizeof(uint32_t));

    m.index_count = index_count;

    // the idea is to add a bunch of UVs at the end
    const size_t actual_vertex_count = vertice_count / 3;
    constexpr size_t float_per_vertex = 5;
    const size_t totalFloats = actual_vertex_count * float_per_vertex;
    m.vertices = (float *) malloc(totalFloats * sizeof(float));
    m.vertice_count = totalFloats;
    m.diffuse_texture_id = m.specular_texture_id = m.emission_texture_id = -1;


    // sets uvs and vertices
    for (size_t v = 0; v < actual_vertex_count; ++v) {
        m.vertices[v * float_per_vertex + 0] = vertices[v * 3 + 0];
        m.vertices[v * float_per_vertex + 1] = vertices[v * 3 + 1];
        m.vertices[v * float_per_vertex + 2] = vertices[v * 3 + 2];

        m.vertices[v * float_per_vertex + 3] = 1;
        m.vertices[v * float_per_vertex + 4] = 1;
    }

    m.program_id = world_unshaded_geometry_program;

    Vector_Mesh_Add(UnshadedMeshes, m);

    return currentId;
}


int Renderer_RegisterTextureFromPath(const char *path, const Texture_Parameters parameters) {
    TextureData texture_data = LoadTexture(path);
    return RegisterTextureFromData(texture_data, parameters);
}


int Renderer_RegisterTexturedMesh(
    const int diffuse_texture_id,
    const int specular_texture_id,
    const int emission_texture_id,
    const float *vertices,
    const size_t vertice_count,
    const uint32_t *indices,
    const size_t index_count
) {
    assert(("Texture should be indexable" && diffuse_texture_id < Vector_Texture_Length(Textures)));
    assert(("Texture should be indexable" && specular_texture_id < Vector_Texture_Length(Textures)));
    assert(("Texture should be indexable" && (emission_texture_id < 0 || emission_texture_id <Vector_Texture_Length(Textures))));

    const int mesh_id = Vector_Mesh_Length(Meshes);
    Mesh m{};

    m.vertice_count = vertice_count;
    m.index_count = index_count;

    m.vertices = (float *) malloc(m.vertice_count * sizeof(float));
    m.indices = (uint32_t *) malloc(m.index_count * sizeof(uint32_t));

    memcpy(m.vertices, vertices, m.vertice_count * sizeof(float));
    memcpy(m.indices, indices, m.index_count * sizeof(uint32_t));

    m.id = mesh_id;
    m.diffuse_texture_id = diffuse_texture_id;
    m.specular_texture_id = specular_texture_id;
    m.emission_texture_id = emission_texture_id;
    m.program_id = world_geometry_program;

    Vector_Mesh_Add(Meshes, m);

    return mesh_id;
}

static int Renderer_RegisterTexturedMesh_WithOwnership(
    const int diffuse_texture_id,
    const int specular_texture_id,
    const int emission_texture_id,
    float *vertices,
    const size_t vertice_count,
    uint32_t *indices,
    const size_t index_count,
    VertexBoneData *vertex_bone_data,
    size_t vertex_bone_data_count
) {
    assert(("Texture should be indexable" && diffuse_texture_id < Vector_Texture_Length(Textures)));
    assert(("Texture should be indexable" && specular_texture_id < Vector_Texture_Length(Textures)));
    assert(("Texture should be indexable" && (emission_texture_id < 0 || emission_texture_id <Vector_Texture_Length(Textures))));

    const int mesh_id = Vector_Mesh_Length(Meshes);
    Mesh m{};

    m.vertice_count = vertice_count;
    m.index_count = index_count;
    m.bone_data_per_vertice_count = vertex_bone_data_count;

    m.vertices = vertices;
    m.indices = indices;

    m.id = mesh_id;
    m.diffuse_texture_id = diffuse_texture_id;
    m.specular_texture_id = specular_texture_id;
    m.emission_texture_id = emission_texture_id;

    m.BoneDataPerVertice = vertex_bone_data;

    if (m.bone_data_per_vertice_count > 0) {
        m.program_id = world_geometry_program_skeletal_models;
    } else {
        m.program_id = world_geometry_program;
    }

    Vector_Mesh_Add(Meshes, m);

    return mesh_id;
}


int Renderer_RegisterTextured_Cross_Mesh(const int texture_id, const float scale) {
    assert(("Support only downsizing" && scale<=1));

    constexpr int total_quads = 2;

    Mesh m{};
    m.vertice_count = quad::vertices_count_uv * total_quads;
    m.vertices = (float *) malloc(m.vertice_count * sizeof(float));

    for (int i = 0; i < total_quads; ++i) {
        memcpy(
            m.vertices + i * quad::vertices_count_uv,
            quad::vertex_data_uv_1_part_texture,
            quad::vertices_count_uv * sizeof(float)
        );
    }
    Matrix4D scale_matrix{scale};
    scale_matrix[3].w = 1;

    Matrix4D translation_matrix{1};
    const float amount_lost_per_side = (1 - scale) / 2;
    translation_matrix[3] = {0, 0, -amount_lost_per_side, 1};


    const auto rotate_45 = rotation_z_matrix4D(DegreeToRadians(45));
    const auto rotate_45_minus = rotation_z_matrix4D(DegreeToRadians(-45));


    const Matrix4D rotations_per_quad[total_quads] = {rotate_45, rotate_45_minus};


    Matrix4D rotations_and_scales_per_quad[total_quads];

    for (int i = 0; i < total_quads; ++i) {
        rotations_and_scales_per_quad[i] = translation_matrix * rotations_per_quad[i] * scale_matrix;
    }


    constexpr int stride = 8;
    // iterate over the vertices which have 8 elements
    for (int i = 0; i < total_quads; i++) {
        const int index_offset = i * quad::vertices_count_uv;
        const Matrix4D rotate_and_scale = rotations_and_scales_per_quad[i];
        const Matrix4D rotate = rotations_per_quad[i];

        for (int j = 0; j < quad::vertices_count_uv; j += stride) {
            const Vector3D transformed_point = transform_point(
                rotate_and_scale,
                Vector3D{
                    m.vertices[index_offset + j + 0],
                    m.vertices[index_offset + j + 1],
                    m.vertices[index_offset + j + 2],
                }
            );

            const Vector3D transformed_normal = transform_vector(
                rotate,
                {
                    m.vertices[index_offset + j + 3],
                    m.vertices[index_offset + j + 4],
                    m.vertices[index_offset + j + 5],
                }
            );

            m.vertices[index_offset + j + 0] = transformed_point.x;
            m.vertices[index_offset + j + 1] = transformed_point.y;
            m.vertices[index_offset + j + 2] = transformed_point.z;
            m.vertices[index_offset + j + 3] = transformed_normal.x;
            m.vertices[index_offset + j + 4] = transformed_normal.y;
            m.vertices[index_offset + j + 5] = transformed_normal.z;
        }
    }


    m.index_count = quad::vertex_indices_count_uv * total_quads;;
    m.indices = (uint32_t *) malloc(m.index_count * sizeof(uint32_t));

    constexpr int total_elements_for_1_quad = quad::vertices_count_uv / stride;
    for (int quad_idx = 0; quad_idx < total_quads; ++quad_idx) {
        const int starting_point = quad_idx * quad::vertex_indices_count_uv;
        for (int i = 0; i < quad::vertex_indices_count_uv; ++i) {
            m.indices[starting_point + i] =
                    quad::vertex_indices_uvs[i] + quad_idx * total_elements_for_1_quad;
        }
    }

    const int currentId = Vector_Mesh_Length(Meshes);
    m.id = currentId;

    m.diffuse_texture_id = texture_id;
    m.program_id = world_geometry_program_cross_textures;

    Vector_Mesh_Add(Meshes, m);

    return currentId;
}


static cstr_uint32_t_hashmap *registered_textures = cstr_uint32_t_Hashmap_Create(1024, 0.9);

int Renderer_Register_Model(const char *path) {
    const ModelData model = LoadModel(path);

    const size_t regular_meshes_to_register = model.mesh_data_count;




    const size_t node_len =model.node_hierarchy_count;
    Matrix4D *node_matrices = (Matrix4D *) calloc(node_len, sizeof(Matrix4D));
    Vector3D *node_positions = (Vector3D *) calloc(node_len, sizeof(Vector3D));
    Vector3D *node_scaling = (Vector3D *) calloc(node_len, sizeof(Vector3D));
    Quaternion *node_quats = (Quaternion *) calloc(node_len, sizeof(Quaternion));

    for (size_t i = 0; i < model.node_hierarchy_count; ++i) {
        const hierarchy_model_node &node = model.node_hierarchy[i];

        node_matrices[i] = node.NodeTransformationMatrix;
        node_positions[i] = node.Position;
        node_scaling[i] = node.Scaling;
        node_quats[i] = node.Rotation;
    }

    Hierarchy_Transform trans_data = {node_matrices, node_positions, node_scaling, node_quats, node_len};

    Model model_to_register{
        (int *) malloc(regular_meshes_to_register * sizeof(int)),
        regular_meshes_to_register,

        model.BoneMatrices,
        model.bone_matrices_count,
        model.node_hierarchy,
        model.node_hierarchy_count,
        trans_data,
        model.Bone_name_to_index_map,
        model.GlobalInverseTransform,
        nullptr,
        0,
        model.Animations,
        model.count_animations,
        model.animation_name_to_index_map
    };

    const int model_id = Vector_Model_Length(Models);

    model_to_register.BoneDataPerVerticeOwningSlice = nullptr;
    bool is_skeletal_model = false;
    for (size_t registration_count = 0; registration_count < regular_meshes_to_register; ++registration_count) {
        const ModelMesh m = model.mesh_data[registration_count];

        const TextureData diffuse_texture = model.diffuse_textures[m.diffuse_index];
        const TextureData specular_texture = model.specular_textures[m.specular_index];

        uint32_t diffuse_texture_id = -1;
        uint32_t specular_texture_id = -1;

        if (diffuse_texture.nrChannels != nil_texture.nrChannels) {
            uint32_t *diffuse_id = cstr_uint32_t_Hashmap_Find(registered_textures, diffuse_texture.texture_name);
            if (diffuse_id) {
                diffuse_texture_id = *diffuse_id;
            } else {
                diffuse_texture_id = RegisterTextureFromData(diffuse_texture);
                cstr_uint32_t_Hashmap_Insert(registered_textures, {diffuse_texture.texture_name, diffuse_texture_id});
            }
        }

        if (specular_texture.nrChannels != nil_texture.nrChannels) {
            uint32_t *specular_id = cstr_uint32_t_Hashmap_Find(registered_textures, specular_texture.texture_name);
            if (specular_id) {
                specular_texture_id = *specular_id;
            } else {
                specular_texture_id = RegisterTextureFromData(specular_texture);
                cstr_uint32_t_Hashmap_Insert(registered_textures, {specular_texture.texture_name, specular_texture_id});
            }
        }

        VertexBoneData *bone_data = nullptr;
        size_t bone_data_count = 0;


        if (m.Type == Skinned) {
            is_skeletal_model = true;
            assert(model.BoneMatrices && " we should have model matrices for the bones!");
            model_to_register.BoneTransformationsCount = model.bone_matrices_count;
            model_to_register.BoneTransformations = (Matrix4D *) calloc(model.bone_matrices_count, sizeof(Matrix4D));
            assert(model_to_register.BoneTransformations && "We got the bone memory thanks");

            int offset_index = model.mesh_base_vertex[registration_count];

            // printf("offset_index: %d", offset_index);
            // printf("\nvertex_count: %llu", m.vertex_count);
            // printf("\nregistration count : %llu", registration_count);

            assert(offset_index + m.vertex_count <=model.BoneDataPerMeshPerVertice_count && "We somehow went past");

            // this is a hack to because i am lazy okay
            // TODO we do 2 copies here ONE in here and one in REGISTERTEXTUREMESH
            // TODO we should fix after the PoC is DONE

            // just start at this address

            // in practice this means we are working with a memory slice
            // this means that the first mesh pointer contains the entirety of the memory we wanna free
            bone_data = &model.BoneDataPerMeshPerVertice[offset_index];
            bone_data_count = m.vertex_count;

            if (!model_to_register.BoneDataPerVerticeOwningSlice) {
                model_to_register.BoneDataPerVerticeOwningSlice = bone_data;
            }
        }


        model_to_register.mesh_ids[registration_count] = Renderer_RegisterTexturedMesh_WithOwnership(
            diffuse_texture_id,
            specular_texture_id,
            -1,
            // TODO THIS IS A HACK that will work because everything is a float. FIX LATER!
            (float *) m.vertices,
            m.vertex_count * 8,
            m.indices,
            m.index_count,
            bone_data,
            bone_data_count
        );
    }


    Vector_Model_Add(Models, model_to_register);

    // add this in the preprocessing stack
    if (is_skeletal_model) {
        Vector_size_t_Add(skeletal_model_indices, model_id);
    }

    return model_id;
}

int Renderer_Register_Directional_Light(const DirectionalLight &light) {
    assert("Registered more lights than possible" && Directional_Lights.num_of_light<MAX_DIRECTIONAL_LIGHTS);
    const int currentId = Directional_Lights.num_of_light;
    Directional_Lights.Lights[currentId] = light;
    ++Directional_Lights.num_of_light;

    const Vector3D light_forward = normalize(light.direction);

    // get a proper orthocanonical basis
    constexpr Vector3D world_basis_x{1, 0, 0};
    constexpr Vector3D world_basis_y{0, 1, 0};
    constexpr Vector3D world_basis_z{0, 0, 1};

    constexpr Vector3D basis[3] = {
        world_basis_x, world_basis_y, world_basis_z
    };

    // calculate a proper ortho basis
    float min_dot = 100;
    Vector3D v_to_use{};
    for (const Vector3D &b_v: basis) {
        const float dot_product = abs(dot(light_forward, b_v));

        if (dot_product < min_dot) {
            v_to_use = b_v;
            min_dot = dot_product;
        }
    }

    const Vector3D light_right = normalize(cross(v_to_use, light_forward));
    const Vector3D light_up = normalize(cross(light_right, light_forward));

    // space matrix for the light
    const Matrix4D light_matrix = {
        Vector3D_To_Vector4D(light_right, 0),
        Vector3D_To_Vector4D(light_up, 0),
        Vector3D_To_Vector4D(light_forward, 0),
        {0, 0, 0, 1}
    };


    Directional_Lights_Matrices.Light_Space_Matrix[currentId] = light_matrix;

    // since the light matrix has no translation we can just transpose it for the inverse
    Directional_Lights_Matrices.Light_Space_Matrix_Inverse[currentId] = transpose(light_matrix);

    Calculate_Directional_Light_MVP_Matrix(currentId);

    return currentId;
}

int Renderer_Register_Point_Light(const PointLight &light) {
    assert("Registered more lights than possible" && Point_Lights.num_of_light<MAX_POINT_LIGHTS);
    const int currentId = Point_Lights.num_of_light;
    Point_Lights.Lights[currentId] = light;
    ++Point_Lights.num_of_light;
    return currentId;
}

int Renderer_Register_Spot_Light(const SpotLight &light) {
    assert("Registered more lights than possible" && Spot_Lights.num_of_light<MAX_SPOT_LIGHTS);
    const int currentId = Spot_Lights.num_of_light;
    Spot_Lights.Lights[currentId] = light;
    ++Spot_Lights.num_of_light;
    return currentId;
}


// we can probably do some post-processing here if we want for the index sorting
void Renderer_FinalizeMeshLoading() {
    SendGeometryDataToTheGPU();
    SendUnshadedGeometryDataToTheGPU();
    SendTextureDataToTheGPU();
    SendLightUBOsToTheGPU();
    SendScreenTextureDataToTheGPU();
}

void Renderer_Draw_Mesh(const int mesh_id, const Transform &transform, const Vector3D color, const Material material) {
    Vector_DrawCommand_Add(DrawCommands, {DrawCommandType::Mesh, mesh_id, transform, material, color});
}

void Renderer_Draw_Model(const int model_id, const Transform &transform, const Vector3D color, const Material material) {
    Vector_DrawCommand_Add(DrawCommands, {DrawCommandType::Static_Model, model_id, transform, material, color});
}

void Renderer_Draw_Skeletal_Model(int model_id, const Transform &transform, Vector3D color, Material material) {
    Vector_DrawCommand_Add(DrawCommands, {DrawCommandType::Skeletal_Model, model_id, transform, material, color});
}

void Renderer_Draw_Mesh_Unshaded(const int mesh_id, const Transform &transform, const Vector3D color) {
    Vector_DrawCommand_Add(DrawCommands, {DrawCommandType::Mesh_Unshaded, mesh_id, transform, {}, color});
}


void Shadow_Pass() {
    // use the buffer shadow map with the proper viewport
    glBindFramebuffer(GL_FRAMEBUFFER, Screen_Texture.buffer_shadow_map);
    glViewport(0, 0, Screen_Texture.texture_shadow_map_depthMap_Width, Screen_Texture.texture_shadow_map_Height);

    // use the default depth clear value and default depth comparison
    glClearDepth(1.0);
    glDepthFunc(GL_LEQUAL);

    // enable polygon offset to deal with shadow acne
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);

    // clamp depth so we won't lose any objects that fall beyond the view frustum
    glEnable(GL_DEPTH_CLAMP);
    for (int shadow_cascade_layer = 0; shadow_cascade_layer < SHADOW_CASCADE_COUNT; ++shadow_cascade_layer) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, Screen_Texture.texture_shadow_map, 0, shadow_cascade_layer);
        glClear(GL_DEPTH_BUFFER_BIT);
        Render_Draw_Commands_To_Shadow_Depth_Buffer(shadow_cascade_layer);
    }

    // restore everything back to the values that rendering assumes we use
    glDisable(GL_DEPTH_CLAMP);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glClearDepth(0);
    glDepthFunc(GL_GEQUAL);
}


void Draw_Without_Anti_Aliasing() {
    // off screen texture pass without anti-aliasing
    glBindFramebuffer(GL_FRAMEBUFFER, Screen_Texture.buffer_screen);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    glViewport(0, 0, Screen_Texture.screen_texture_Width, Screen_Texture.screen_texture_Height);
    ExecuteDrawCommands();

    Draw_Cursor();
    DEBUG_Draw_All_The_Stuff();
    // screen pass
    Draw_To_Screen_Texture();
}


void Draw_With_Anti_Aliasing() {
    // off screen texture pass with anti-aliasing
    glBindFramebuffer(GL_FRAMEBUFFER, Screen_Texture.buffer_multisampling);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    glViewport(0, 0, Screen_Texture.screen_texture_Width, Screen_Texture.screen_texture_Height);
    ExecuteDrawCommands();

    Draw_Cursor();
    DEBUG_Draw_All_The_Stuff();

    // blit the anti alias buffer
    glBindFramebuffer(GL_FRAMEBUFFER, Screen_Texture.buffer_screen);
    glClear(GL_COLOR_BUFFER_BIT);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, Screen_Texture.buffer_multisampling);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, Screen_Texture.buffer_screen);
    glBlitFramebuffer(0, 0, Screen_Texture.screen_texture_Width, Screen_Texture.screen_texture_Height, 0, 0, Screen_Texture.screen_texture_Width,
                      Screen_Texture.screen_texture_Height, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    // screen pass
    Draw_To_Screen_Texture();
}

void Draw_To_Screen_Texture() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, Screen_Texture.Width, Screen_Texture.Height);

    // clear the color of the screen buffer
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // since we are only drawin on the screen we don't need any of those things so we disable them
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);

    glUseProgram(Screen_Texture.screen_texture_program);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, Screen_Texture.texture_screen);

    glBindVertexArray(Screen_Texture.VAO);
    glDrawElements(GL_TRIANGLES, Screen_Texture.IndexCount, GL_UNSIGNED_INT, nullptr);

    // restore the flags now that we are done drawing on the screen
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_STENCIL_TEST);
    glEnable(GL_BLEND);
}

void ExecuteDrawCommands() {
    for (int i = 0; i < Vector_DrawCommand_Length(DrawCommands); ++i) {
        const DrawCommand draw_command = DrawCommands->data[i];
        switch (draw_command.Type) {
            case DrawCommandType::None: {
                assert("Shouldn't issue a no op command" && 0);
                break;
            }
            case DrawCommandType::Mesh: {
                const Mesh mesh = Meshes->data[draw_command.Draw_Entity_Id];
                Draw(mesh.program_id, mesh, draw_command.Transform, draw_command.Color, draw_command.Material);
                break;
            }
            case DrawCommandType::Static_Model: {
                const Model model = Models->data[draw_command.Draw_Entity_Id];
                for (size_t j = 0; j < model.mesh_count; ++j) {
                    const Mesh mesh = Meshes->data[model.mesh_ids[j]];
                    Draw(mesh.program_id, mesh, draw_command.Transform, draw_command.Color, draw_command.Material);
                }
                break;
            }
            case DrawCommandType::Skeletal_Model: {
                // just drawing will probably not cut it but we are close bro!
                const Model model = Models->data[draw_command.Draw_Entity_Id];
                for (size_t j = 0; j < model.mesh_count; ++j) {
                    const Mesh mesh = Meshes->data[model.mesh_ids[j]];
                    glUseProgram(mesh.program_id);
                    const GLint skeletal_matrix_id = glGetUniformLocation(mesh.program_id, "gBones");
                    glUniformMatrix4fv(skeletal_matrix_id, model.BoneTransformationsCount, GL_FALSE, &model.BoneTransformations[0].column_vectors[0].x);
                    Draw(mesh.program_id, mesh, draw_command.Transform, draw_command.Color, draw_command.Material);
                }
                break;
            }
            case DrawCommandType::Mesh_Unshaded: {
                Draw_Mesh_Unshaded(draw_command.Draw_Entity_Id, draw_command.Transform, draw_command.Color);
                break;
            }
        }
    }
}

// hierarchy pass;

struct key_fram_indices {
    size_t start;
    size_t end;

    bool operator==(const key_fram_indices &other) const {
        return this->start == other.start && this->end == other.end;
    }
};


const key_fram_indices NO_KEY = {(size_t) -1, (size_t) -1};

struct key_search_results {
    key_fram_indices PositionKeys;
    key_fram_indices ScaleKeys;
    key_fram_indices RotationKeys;
};


key_search_results Find_Keys_For_Channel(
    const Animation_Channel &channel, double anim_time_ticks) {
    key_search_results result{};
    const key_fram_indices NO_INTERPOLATION_FIRST_KEY{0, 0};
    const size_t last_key_pos = channel.count_position_keys - 1;
    const key_fram_indices NO_INTERPOLATION_POS_LAST_KEY{last_key_pos, last_key_pos};

    if (channel.count_position_keys == 0) {
        result.PositionKeys = NO_KEY;
    } else if (channel.count_position_keys == 1) {
        result.PositionKeys = NO_INTERPOLATION_FIRST_KEY;
    } else if (channel.count_position_keys != 0) {
        if (channel.position_keys[0].time >= anim_time_ticks) {
            result.PositionKeys = NO_INTERPOLATION_FIRST_KEY;
        } else if (channel.position_keys[last_key_pos].time <= anim_time_ticks) {
            result.PositionKeys = NO_INTERPOLATION_POS_LAST_KEY;
        } else {
            size_t current_pos_key = -1;
            for (size_t i_pos = 0; i_pos < channel.count_position_keys; ++i_pos) {
                if (channel.position_keys[i_pos].time >= anim_time_ticks) {
                    current_pos_key = i_pos;
                    break;
                }
            }
            if (current_pos_key == -1) {
                fprintf(stderr, " Failed to get a key for an animation that should have one");
                exit(1);
            }
            size_t prev_pos_key = current_pos_key - 1;
            result.PositionKeys = {prev_pos_key, current_pos_key};
        }
    }


    const size_t scale_last_key = channel.count_scaling_keys - 1;
    const key_fram_indices NO_INTERPOLATION_SCALE_LAST_KEY{scale_last_key, scale_last_key};

    if (channel.count_scaling_keys == 0) {
        result.ScaleKeys = NO_KEY;
    } else if (channel.count_scaling_keys == 1) {
        result.ScaleKeys = NO_INTERPOLATION_FIRST_KEY;
    } else if (channel.count_scaling_keys != 0) {
        if (channel.scaling_keys[0].time >= anim_time_ticks) {
            result.ScaleKeys = NO_INTERPOLATION_FIRST_KEY;
        } else if (channel.scaling_keys[scale_last_key].time <= anim_time_ticks) {
            result.ScaleKeys = NO_INTERPOLATION_SCALE_LAST_KEY;
        } else {
            size_t current_scaling_key = -1;
            for (size_t i_scale = 0; i_scale < channel.count_scaling_keys; ++i_scale) {
                if (channel.scaling_keys[i_scale].time >= anim_time_ticks) {
                    current_scaling_key = i_scale;
                    break;
                }
            }
            if (current_scaling_key == -1) {
                fprintf(stderr, " Failed to get a key for an animation that should have one");
                exit(1);
            }
            size_t prev_scaling_key = current_scaling_key - 1;
            result.ScaleKeys = {prev_scaling_key, current_scaling_key};
        }
    }

    const size_t rotation_last_key = channel.count_rotation_keys - 1;
    const key_fram_indices NO_INTERPOLATION_ROTATION_LAST_KEY{rotation_last_key, rotation_last_key};


    if (channel.count_rotation_keys == 0) {
        result.RotationKeys = NO_KEY;
    } else if (channel.count_rotation_keys == 1) {
        result.RotationKeys = NO_INTERPOLATION_FIRST_KEY;
    } else if (channel.count_rotation_keys != 0) {
        if (channel.rotation_keys[0].time >= anim_time_ticks) {
            result.RotationKeys = NO_INTERPOLATION_FIRST_KEY;
        } else if (channel.rotation_keys[rotation_last_key].time <= anim_time_ticks) {
            result.RotationKeys = NO_INTERPOLATION_ROTATION_LAST_KEY;
        } else {
            size_t current_rotation_key = -1;
            for (size_t i_rotation = 0; i_rotation < channel.count_rotation_keys; ++i_rotation) {
                if (channel.rotation_keys[i_rotation].time >= anim_time_ticks) {
                    current_rotation_key = i_rotation;
                    break;
                }
            }
            if (current_rotation_key == -1) {
                fprintf(stderr, " Failed to get a key for an animation that should have one");
                exit(1);
            }
            size_t prev_rotation_key = current_rotation_key - 1;
            result.RotationKeys = {prev_rotation_key, current_rotation_key};
        }
    }
    return result;
}

Vector3D lerp_vector_keys(double anim_time_ticks, const Vector_Key &start_key, const Vector_Key &end_key) {
    const double time_start = start_key.time;
    const double time_end = end_key.time;
    const double total_time_to_cross = time_end - time_start;
    const double blend_factor = (anim_time_ticks - time_start) / total_time_to_cross;

    return Lerp(start_key.Value, end_key.Value, (float) blend_factor);
}

Quaternion slerp_quat_keys(double anim_time_ticks, const Quaternion_Key &start_key, const Quaternion_Key &end_key) {
    const double time_start = start_key.time;
    const double time_end = end_key.time;
    const double total_time_to_cross = time_end - time_start;
    const double blend_factor = (anim_time_ticks - time_start) / total_time_to_cross;

    return Slerp(start_key.Value, end_key.Value, blend_factor);
}

void sample_local_pose_for_animation(
    const Animation &anim_data,
    const double &anim_time_ticks,
    const Hierarchy_Transform
    &node_trans_data) {
    for (size_t i_c = 0; i_c < anim_data.Channel_count; ++i_c) {
        const Animation_Channel &channel = anim_data.Channels[i_c];

        const key_search_results key_results = Find_Keys_For_Channel(channel, anim_time_ticks);

        const bool noKey = key_results.PositionKeys == NO_KEY &&
                           key_results.ScaleKeys == NO_KEY &&
                           key_results.RotationKeys == NO_KEY;

        if (noKey) {
            continue;
        }

        Vector3D position = node_trans_data.Positions[channel.node_index];
        if (key_results.PositionKeys != NO_KEY) {
            if (key_results.PositionKeys.start == key_results.PositionKeys.end) {
                position = channel.position_keys[key_results.PositionKeys.start].Value;
            } else {
                const Vector_Key &start_key = channel.position_keys[key_results.PositionKeys.start];
                const Vector_Key &end_key = channel.position_keys[key_results.PositionKeys.end];
                position = lerp_vector_keys(anim_time_ticks, start_key, end_key);
            }
        }

        Vector3D scaling = node_trans_data.Scalings[channel.node_index];
        if (key_results.ScaleKeys != NO_KEY) {
            if (key_results.ScaleKeys.start == key_results.ScaleKeys.end) {
                scaling = channel.scaling_keys[key_results.ScaleKeys.start].Value;
            } else {
                const Vector_Key &start_key = channel.scaling_keys[key_results.ScaleKeys.start];
                const Vector_Key &end_key = channel.scaling_keys[key_results.ScaleKeys.end];
                scaling = lerp_vector_keys(anim_time_ticks, start_key, end_key);
            }
        }

        Quaternion rotation = node_trans_data.Rotations[channel.node_index];
        if (key_results.RotationKeys != NO_KEY) {
            if (key_results.RotationKeys.start == key_results.RotationKeys.end) {
                rotation = channel.rotation_keys[key_results.RotationKeys.start].Value;
            } else {
                const Quaternion_Key &start_key = channel.rotation_keys[key_results.RotationKeys.start];
                const Quaternion_Key &end_key = channel.rotation_keys[key_results.RotationKeys.end];
                rotation = slerp_quat_keys(anim_time_ticks, start_key, end_key);
            }
        }

        Matrix3D scale_matrix = Matrix3D_from_scale_vector(scaling);
        Matrix3D rotation_matrix = rotation.GetRotationMatrix();
        Matrix3D intermediate_result = rotation_matrix * scale_matrix;

        Matrix4D &final_trans = node_trans_data.node_transformation_matrices[channel.node_index];

        final_trans.column_vectors[0] = Vector3D_To_Vector4D(intermediate_result[0], 0);
        final_trans.column_vectors[1] = Vector3D_To_Vector4D(intermediate_result[1], 0);
        final_trans.column_vectors[2] = Vector3D_To_Vector4D(intermediate_result[2], 0);
        final_trans.column_vectors[3] = Vector3D_To_Vector4D(position, 1);
    }
}

void printMatrix4d(Matrix4D &m) {
}

void Skeletal_Pass(double delta_seconds) {
    // if we want to be more precise
    // a single model can be used by many diff instances
    // this is a POC to first make this work for a single model

    size_t anim_index = 0;

    for (size_t i = 0; i < Vector_size_t_Length(skeletal_model_indices); ++i) {
        const size_t index = skeletal_model_indices->data[i];
        Model &m = Models->data[index];
        const hierarchy_model_node *const hierarchy = m.node_hierarchy;
        Hierarchy_Transform &node_trans_data = m.node_transformation_data;

        // initialize all the node transformation matrices
        for (size_t n = 0; n < node_trans_data.count_nodes; ++n) {
            node_trans_data.node_transformation_matrices[n] = hierarchy[n].NodeTransformationMatrix;
        }


        // we picked our animation
        const Animation &anim_data = m.Animations[anim_index];

        // add ticks to animations and mod them
        m.anim_time_ticks += anim_data.Ticks_Per_Second * delta_seconds;
        m.anim_time_ticks = fmod(m.anim_time_ticks , anim_data.Duration);

        // sampple for those ticks
        sample_local_pose_for_animation(anim_data, m.anim_time_ticks, node_trans_data);

        Matrix4D *const node_transformations = node_trans_data.node_transformation_matrices;
        for (size_t j = 0; j < node_trans_data.count_nodes; ++j) {
            const size_t parent_ID = hierarchy[j].parentID;
            Matrix4D parent_matrix = node_transformations[parent_ID];
            node_transformations[j] = parent_matrix * node_transformations[j];

            // this is a bone
            size_t bone_index = hierarchy[j].bone_index;
            if (bone_index != NO_BONE_NODE) {
                m.BoneTransformations[bone_index] = m.GlobalInverseTransform * node_transformations[j] * m.BoneMatrices[bone_index].OffsetMatrix;
            }
        }

        // for (size_t k = 0; k < m.BoneTransformationsCount; ++k) {
        //     Matrix4D mat = m.BoneTransformations[k];
        //     printf("Bone  %d", k);
        //     printf("Mat={\n");
        //     for (int i = 0; i < 4; i++) {
        //         Vector4D v = mat[i];
        //         fprintf(stdout, "%f %f %f %f\n", v.x, v.y, v.z, v.w);
        //     }
        //     printf("}\n");
        // }
    }

    //exit(1);
}

void Renderer_ResolveDrawCalls(double delta_in_ms) {
    const double delta_in_seconds = delta_in_ms / 1000;
    Skeletal_Pass(delta_in_seconds);
    Shadow_Pass();
    if (Screen_Texture.Samples > 0) {
        Draw_With_Anti_Aliasing();
    } else {
        Draw_Without_Anti_Aliasing();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer_FrameEnd() {
    SDL_GL_SwapWindow(window);
}


void Renderer_Destroy() {

    for (size_t i = 0; i < Vector_Model_Length(Models); ++i) {
        const Model m = Models->data[i];
        for (size_t j=0;j<m.mesh_count;++j) {
            Mesh& m = Meshes->data[j];
            asset_loader_free(m.indices);
            asset_loader_free(m.vertices);
            m.indices=nullptr;
            m.vertices=nullptr;
            m.BoneDataPerVertice=nullptr;
        }
        free(m.mesh_ids);
        asset_loader_free(m.BoneDataPerVerticeOwningSlice);
    }

    for (size_t i = 0; i < Vector_Mesh_Length(Meshes); ++i) {
        const Mesh m = Meshes->data[i];
        glDeleteVertexArrays(1, &m.VAO);
        glDeleteBuffers(1, &m.VBO);
        glDeleteBuffers(1, &m.VBE);
        glDeleteBuffers(1, &m.VBO_Skeletal);
        free(m.indices);
        free(m.vertices);
    }

    for (size_t i = 0; i < Vector_Mesh_Length(UnshadedMeshes); ++i) {
        const Mesh m = UnshadedMeshes->data[i];
        glDeleteVertexArrays(1, &m.VAO);
        glDeleteBuffers(1, &m.VBO);
        glDeleteBuffers(1, &m.VBE);
        free(m.indices);
        free(m.vertices);
    }

    glDeleteVertexArrays(1, &cursor_vao);
    glDeleteBuffers(1, &cursor_vbo);

    glDeleteBuffers(1, &ViewMatricesBlock);
    glDeleteFramebuffers(1, &Screen_Texture.buffer_screen);
    SDL_DestroyWindow(window);
    SDL_GL_DestroyContext(open_gl_context);
    SDL_Quit();

    Vector_Mesh_Free(Meshes);
    Vector_Mesh_Free(UnshadedMeshes);
    Vector_Model_Free(Models);
    Vector_Texture_Free(Textures);
    Vector_DrawCommand_Free(DrawCommands);
    Vector_size_t_Free(skeletal_model_indices);
}


void Renderer_ResolutionChanged(const int new_screen_width, const int new_screen_height) {
    Set_Resolution_Params(new_screen_width, new_screen_height);
    Calculate_Directional_Light_MVP_Matrix(0);
    Upload_Directional_Light_Data_To_GPU();
}


void Renderer_CameraUpdate() {
    Set_Camera_Params();
    Calculate_Directional_Light_MVP_Matrix(0);
    Upload_Directional_Light_Data_To_GPU();
}

void Renderer_Change_Emission(const int mesh_id, const int emission_texture_id) {
    Meshes->data[mesh_id].emission_texture_id = emission_texture_id;
}

void Draw_Cursor() {
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(cursor_program);
    glBindVertexArray(cursor_vao);
    glDrawArrays(GL_LINES, 0, 4);
    glBindVertexArray(0);
    glUseProgram(0);
    glEnable(GL_STENCIL_TEST);
    glEnable(GL_DEPTH_TEST);
}

void Upload_Directional_Light_Data_To_GPU() {
    // upload the light data to the gpu
    glBindBuffer(GL_UNIFORM_BUFFER, Directional_Lights_Block);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(Directional_Lights), &Directional_Lights);
}

void SendLightUBOsToTheGPU() {
    glBindBuffer(GL_UNIFORM_BUFFER, Point_Lights_Block);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(Point_Lights), &Point_Lights);

    Upload_Directional_Light_Data_To_GPU();

    glBindBuffer(GL_UNIFORM_BUFFER, Spot_Lights_Block);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(Spot_Lights), &Spot_Lights);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void SendGeometryDataToTheGPU() {
    const int pos_location_attr = 0;
    const int normal_location_attr = 1;
    const int uv_location_attr = 2;
    const int BoneIDs_location_attr = 3;
    const int Weights_location_attr = 4;
    for (int i = 0; i < Vector_Mesh_Length(Meshes); ++i) {
        auto &m = Meshes->data[i];

        glGenVertexArrays(1, &m.VAO);
        glBindVertexArray(m.VAO);

        glGenBuffers(1, &m.VBO);
        glBindBuffer(GL_ARRAY_BUFFER, m.VBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(float) * m.vertice_count, m.vertices, GL_STATIC_DRAW);

        constexpr int float_per_vertex = 8;

        glEnableVertexAttribArray(pos_location_attr);
        glVertexAttribPointer(pos_location_attr, 3, GL_FLOAT, GL_FALSE, float_per_vertex * sizeof(float), nullptr);

        glEnableVertexAttribArray(normal_location_attr);
        glVertexAttribPointer(normal_location_attr, 3, GL_FLOAT, GL_FALSE, float_per_vertex * sizeof(float),
                              reinterpret_cast<void *>(3 * sizeof(float)));


        glEnableVertexAttribArray(uv_location_attr);
        glVertexAttribPointer(uv_location_attr, 2, GL_FLOAT, GL_FALSE, float_per_vertex * sizeof(float),
                              reinterpret_cast<void *>(6 * sizeof(float)));

        glGenBuffers(1, &m.VBE);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.VBE);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint32_t) * m.index_count, m.indices, GL_STATIC_DRAW);

        if (m.bone_data_per_vertice_count > 0) {
            glGenBuffers(1, &m.VBO_Skeletal);
            glBindBuffer(GL_ARRAY_BUFFER, m.VBO_Skeletal);
            glBufferData(GL_ARRAY_BUFFER, sizeof(VertexBoneData) * m.bone_data_per_vertice_count, m.BoneDataPerVertice, GL_STATIC_DRAW);

            glEnableVertexAttribArray(BoneIDs_location_attr);
            glVertexAttribIPointer(BoneIDs_location_attr, MAX_NUM_BONES_PER_VERTEX,GL_UNSIGNED_INT, sizeof(VertexBoneData), nullptr);

            glEnableVertexAttribArray(Weights_location_attr);
            glVertexAttribPointer(Weights_location_attr, MAX_NUM_BONES_PER_VERTEX,GL_FLOAT, GL_FALSE, sizeof(VertexBoneData),
                                  reinterpret_cast<void *>(MAX_NUM_BONES_PER_VERTEX * sizeof(uint32_t)));
        }

        // generate the buffer here for the other data please
        // our vertex bone data is nicely packed per vertice per mesh
        // so we can literally sent it over
        // as long as we tranlate our data wisely ;)

        // we have up to n vertices

        free(m.vertices);
        m.vertices = nullptr;

        free(m.indices);
        m.indices = nullptr;

        // WE DONT FREE THIS. THE MODEL FREES THIS
        // free(m.BoneDataPerVertice);
        // m.BoneDataPerVertice = nullptr;
    }
}

void DEBUG_SendPointDataToTheGPU(const Vector3D *points, const float *densities, size_t count) {
    glEnable(GL_PROGRAM_POINT_SIZE);
    glPointSize(3.5);
    const int pos_location_attr = 0;
    const int density_location_attr = 1;

    point_count=count;

    if (DEBUG_point_vao!=-1) {

        glBindBuffer(GL_ARRAY_BUFFER, DEBUG_point_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(Vector3D) * count, points, GL_STATIC_DRAW);

        glBindBuffer(GL_ARRAY_BUFFER, DEBUG_density_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(float) * count, densities, GL_DYNAMIC_DRAW);
        return;
    }

    glGenVertexArrays(1, &DEBUG_point_vao);
    glBindVertexArray(DEBUG_point_vao);

    glGenBuffers(1, &DEBUG_point_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, DEBUG_point_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vector3D) * count, points, GL_STATIC_DRAW);

    glEnableVertexAttribArray(pos_location_attr);
    glVertexAttribPointer(pos_location_attr, 3, GL_FLOAT, GL_FALSE, sizeof(Vector3D), nullptr);


    glGenBuffers(1, &DEBUG_density_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, DEBUG_density_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * count, densities, GL_DYNAMIC_DRAW);


    glEnableVertexAttribArray(density_location_attr);
    glVertexAttribPointer(density_location_attr, 1, GL_FLOAT, GL_FALSE, sizeof(float), nullptr);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

}

void DEBUG_SendGridDataToTheGPU(const Vector3D *grid_vertices, size_t count) {
    const int pos_location_attr = 0;

    grid_count=count;

    if (DEBUG_grid_vao!=-1) {

        glBindBuffer(GL_ARRAY_BUFFER, DEBUG_grid_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(Vector3D) * count, grid_vertices, GL_STATIC_DRAW);
        return;
    }

    glGenVertexArrays(1, &DEBUG_grid_vao);
    glBindVertexArray(DEBUG_grid_vao);

    glGenBuffers(1, &DEBUG_grid_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, DEBUG_grid_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vector3D) * count, grid_vertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(pos_location_attr);
    glVertexAttribPointer(pos_location_attr, 3, GL_FLOAT, GL_FALSE, sizeof(Vector3D), nullptr);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void DEBUG_SendCircleCursorDataToTheGPU(const Vector3D *grid_vertices, size_t count, Vector3D color) {
    const int pos_location_attr = 0;

    cursor_point_count=count;
    if (DEBUG_brush_cursor_vao!=-1) {

        // upload the trans!(or make a new method!)
        // NO OP . play with the trans
        return;
    }

    glGenVertexArrays(1, &DEBUG_brush_cursor_vao);
    glBindVertexArray(DEBUG_brush_cursor_vao);

    glGenBuffers(1, &DEBUG_brush_cursor_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, DEBUG_brush_cursor_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vector3D) * count, grid_vertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(pos_location_attr);
    glVertexAttribPointer(pos_location_attr, 3, GL_FLOAT, GL_FALSE, sizeof(Vector3D), nullptr);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glUseProgram(DEBUG_brush_cursor_program);
    const GLint point_color_id = glGetUniformLocation(DEBUG_brush_cursor_program, "color");
    glUniform3fv(point_color_id, 1, &color.x);
}

void DEBUG_Update_Brush_Trans(Vector3D trans) {
    cursor_translation_from_origin=trans;
}

void DEBUG_SendContourDataToTheGPU(const Line2D *lines, size_t count) {
    const int pos_location_attr = 0;

    line_count=count;

    if (DEBUG_contour_vao!=-1) {

        glBindBuffer(GL_ARRAY_BUFFER, DEBUG_contour_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(Line2D) * count, lines, GL_STATIC_DRAW);
        return;
    }

    glGenVertexArrays(1, &DEBUG_contour_vao);
    glBindVertexArray(DEBUG_contour_vao);

    glGenBuffers(1, &DEBUG_contour_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, DEBUG_contour_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Line2D) * count, lines, GL_STATIC_DRAW);

    glEnableVertexAttribArray(pos_location_attr);
    glVertexAttribPointer(pos_location_attr, 3, GL_FLOAT, GL_FALSE, sizeof(Vector3D), nullptr);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

}

void DEBUG_SendContour3DDataToTheGPU(const Vector3D *vertices, size_t count, const uint32_t* indices, size_t index_count) {
    const int pos_location_attr = 0;

    triangle_count_3d_contour=index_count/3;

    if (DEBUG_contour3D_vao!=-1) {
        glBindBuffer(GL_ARRAY_BUFFER, DEBUG_contour3D_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(Vector3D) * count, vertices, GL_STATIC_DRAW);

        glBindVertexArray(DEBUG_contour3D_vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, DEBUG_contour3D_vbe);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint32_t)*index_count,indices,GL_STATIC_DRAW);
        glBindVertexArray(0);

        return;
    }

    glGenVertexArrays(1, &DEBUG_contour3D_vao);
    glBindVertexArray(DEBUG_contour3D_vao);

    glGenBuffers(1, &DEBUG_contour3D_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, DEBUG_contour3D_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vector3D) * count, vertices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(pos_location_attr);
    glVertexAttribPointer(pos_location_attr, 3, GL_FLOAT, GL_FALSE, sizeof(Vector3D), nullptr);

    glGenBuffers(1, &DEBUG_contour3D_vbe);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, DEBUG_contour3D_vbe);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint32_t)*index_count,indices,GL_STATIC_DRAW);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

}

static float DEBUG_Slice_layer=0;

void DEBUG_Modify_Slice_Layer(int value) {
    const GLint slice_layer_id = glGetUniformLocation(DEBUG_contour_program, "z_layer");

    DEBUG_Slice_layer += value;
    glUniform1fv(slice_layer_id, 1, &DEBUG_Slice_layer);
}

void Debug_Draw_Grid() {
    glUseProgram(DEBUG_contour_program);
    glBindVertexArray(DEBUG_grid_vao);


    glLineWidth(1.0f);

    const GLint color_id =glGetUniformLocation(DEBUG_contour_program, "color");
    Vector3D v{0.25f, 0.25f, 0.25f};
    glUniform3fv(color_id, 1, &v.x);

    glDrawArrays(GL_LINES, 0, grid_count);
    glLineWidth(1.0f);



    glBindVertexArray(0);
    glUseProgram(0);
}


void DEBUG_Draw_Contours() {
    glUseProgram(DEBUG_contour_program);
    glBindVertexArray(DEBUG_contour_vao);

    const GLint color_id =glGetUniformLocation(DEBUG_contour_program, "color");
    Vector3D v{1,1,0};
    glUniform3fv(color_id, 1, &v.x);

    glDrawArrays(GL_LINES, 0, line_count*2);

    glBindVertexArray(0);
    glUseProgram(0);
}

void DEBUG_Draw_3DContours() {
    glUseProgram(DEBUG_contour3D_program);
    glBindVertexArray(DEBUG_contour3D_vao);

    const GLint color_id =glGetUniformLocation(DEBUG_contour3D_program, "color");
    Vector3D v{1,1,0};
    glUniform3fv(color_id, 1, &v.x);

    glDrawElements(GL_TRIANGLES, triangle_count_3d_contour*3,GL_UNSIGNED_INT, nullptr);


    glBindVertexArray(0);
    glUseProgram(0);
}


void DEBUG_Draw_Points() {
    glUseProgram(DEBUG_point_program);
    glBindVertexArray(DEBUG_point_vao);

    const GLint voxel_color = glGetUniformLocation(DEBUG_point_program, "z_layer");
    glUniform1fv(voxel_color, 1, &DEBUG_Slice_layer);

    glDrawArrays(GL_POINTS, 0, point_count);

    glBindVertexArray(0);
    glUseProgram(0);
}

void Debug_Draw_Brush() {
    glUseProgram(DEBUG_brush_cursor_program);

    glBindVertexArray(DEBUG_brush_cursor_vao);

    // move this to init!

    const GLint translation_id = glGetUniformLocation(DEBUG_brush_cursor_program, "translation");
    glUniform3fv(translation_id, 1, &cursor_translation_from_origin.x);

    glDrawArrays(GL_LINE_LOOP, 0, cursor_point_count);

    glBindVertexArray(0);
    glUseProgram(0);
}

void DEBUG_Draw_All_The_Stuff() {
    //Debug_Draw_Brush();
    //Debug_Draw_Grid();
    DEBUG_Draw_3DContours();
    //DEBUG_Draw_Contours();
    //DEBUG_Draw_Points();
}


// this is for untextured meshes ;)
void SendUnshadedGeometryDataToTheGPU() {
    for (int i = 0; i < Vector_Mesh_Length(UnshadedMeshes); ++i) {
        auto &light = UnshadedMeshes->data[i];
        glUseProgram(light.program_id);

        glGenVertexArrays(1, &light.VAO);
        glBindVertexArray(light.VAO);

        glGenBuffers(1, &light.VBO);
        glBindBuffer(GL_ARRAY_BUFFER, light.VBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(float) * light.vertice_count, light.vertices, GL_STATIC_DRAW);

        constexpr int float_per_vertex = 5;
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, float_per_vertex * sizeof(float), nullptr);

        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE,
                              float_per_vertex * sizeof(float),
                              reinterpret_cast<void *>(3 * sizeof(float))
        );

        glGenBuffers(1, &light.VBE);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, light.VBE);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint32_t) * light.index_count, light.indices, GL_STATIC_DRAW);

        free(light.vertices);
        light.vertices = nullptr;

        free(light.indices);
        light.indices = nullptr;
    }
}

void SendTextureDataToTheGPU() {
    for (size_t i = 0; i < Vector_Texture_Length(Textures); ++i) {
        Texture &t = Textures->data[i];
        glGenTextures(1, &t.texture_id);
        glBindTexture(GL_TEXTURE_2D, t.texture_id);
        // set the texture wrapping/filtering options (on the currently bound texture object)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, static_cast<GLint>(t.WrapMode_S));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, static_cast<GLint>(t.WrapMode_T));
        // glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        // glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

        const int format = t.loaded_texture_type == TextureType::RGB ? GL_RGB : GL_RGBA;

        int internal_format = 0;
        switch (t.stored_texture_storage) {
            case TextureType::SRGB_ALPHA:
                internal_format = GL_SRGB8_ALPHA8;
                break;
            case TextureType::SRGB:
                internal_format = GL_SRGB8;
                break;
            case TextureType::RGB:
                internal_format = GL_RGB;
                break;
            case TextureType::RGB_ALPHA:
                internal_format = GL_RGBA;
                break;
        }

        assert(internal_format!=0);

        glTexImage2D(GL_TEXTURE_2D, 0, internal_format, t.width, t.height, 0, format, GL_UNSIGNED_BYTE, t.bytes);
        glGenerateMipmap(GL_TEXTURE_2D);
        asset_loader_free((void*)t.bytes);
        asset_loader_free((void*)t.path);
        t.bytes = nullptr;
        t.path = nullptr;
    }
}


Matrix4D rotation_by_vector_matrix4D(const Vector3D &v_comps_in_radians) {
    const Matrix4D m_z = rotation_z_matrix4D(v_comps_in_radians.z);
    const Matrix4D m_y = rotation_y_matrix4D(v_comps_in_radians.y);
    const Matrix4D m_x = rotation_x_matrix4D(v_comps_in_radians.x);

    return m_z * m_x * m_y;
}

Matrix4D calculate_model_matrix_from_transform(const Transform &transform) {
    const Matrix4D rotation_matrix = rotation_by_vector_matrix4D(transform.Rotation);
    const Matrix4D scale_matrix = scale_matrix4D(transform.Scale);
    const Matrix4D translation_matrix = translation_matrix4D(transform.Position);

    return translation_matrix * rotation_matrix * scale_matrix;
}

Matrix3D calculate_matrix3d_for_normals_from_model_matrix(const Matrix4D &model_matrix) {
    return transpose(inverse(Matrix3D{
        {model_matrix[0].x, model_matrix[0].y, model_matrix[0].z},
        {model_matrix[1].x, model_matrix[1].y, model_matrix[1].z},
        {model_matrix[2].x, model_matrix[2].y, model_matrix[2].z},
    }));
}

void Draw(const unsigned int program_to_use, const Mesh &mesh, const Transform &transform, const Vector3D color,
          const Material material) {
    glUseProgram(program_to_use);


    // this means all programs need this uniform
    const GLint voxel_color = glGetUniformLocation(program_to_use, "voxel_color");
    const GLint view_pos_id = glGetUniformLocation(program_to_use, "view_position");


    const GLuint diffuse_texture_id = mesh.diffuse_texture_id == -1
                                          ? defaultTexture
                                          : Textures->data[mesh.diffuse_texture_id].texture_id;
    const GLuint specular_texture_id = mesh.specular_texture_id == -1
                                           ? defaultEmissionTexture
                                           : Textures->data[mesh.specular_texture_id].texture_id;

    const GLuint emission_texture_id = mesh.emission_texture_id == -1
                                           ? defaultEmissionTexture
                                           : Textures->data[mesh.emission_texture_id].texture_id;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, diffuse_texture_id);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, specular_texture_id);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, emission_texture_id);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Screen_Texture.texture_shadow_map);
    glBindVertexArray(mesh.VAO);

    const Vector4D color_4{color.x, color.y, color.z, 1};
    glUniform4fv(voxel_color, 1, &color_4.x);
    glUniform3fv(view_pos_id, 1, &SceneCamera->position.x);

    const Matrix4D model_matrix = calculate_model_matrix_from_transform(transform);
    const GLint model_matrix_id = glGetUniformLocation(program_to_use, "model_matrix");
    glUniformMatrix4fv(model_matrix_id, 1, GL_FALSE, &model_matrix[0].x);

    const Matrix3D model_matrix_for_normals = calculate_matrix3d_for_normals_from_model_matrix(model_matrix);
    const GLint model_matrix_for_normals_id = glGetUniformLocation(program_to_use, "model_matrix_for_normals");
    glUniformMatrix3fv(model_matrix_for_normals_id, 1, GL_FALSE, &model_matrix_for_normals[0].x);

    const GLint material_diffuse_id = glGetUniformLocation(program_to_use, "material.diffuse");
    glUniform1i(material_diffuse_id, 0);

    const GLint material_specular_id = glGetUniformLocation(program_to_use, "material.specular");
    glUniform1i(material_specular_id, 1);

    const GLint material_emission_id = glGetUniformLocation(program_to_use, "material.emission");
    glUniform1i(material_emission_id, 2);

    const GLint material_shineness_id = glGetUniformLocation(program_to_use, "material.shininess");
    glUniform1fv(material_shineness_id, 1, &material.shininess);

    // shadow map
    // TODO similarly here we are using one shadow mapping shader program but this only
    // TODO works if we only have one directional light to worry about
    const GLint shadow_map_id = glGetUniformLocation(program_to_use, "shadowMap");
    glUniform1i(shadow_map_id, 3);

    Plane planes_in_object_space[SHADOW_CASCADE_COUNT - 1]{};

    for (int i = 1; i <= SHADOW_CASCADE_COUNT - 1; ++i) {
        const Plane &p = cascade_mapping.frustum_front_plane_world_space[i - 1];
        planes_in_object_space[i - 1] = transform_plane(model_matrix, p);
    }

    const GLint cascade_planes_object_space_id = glGetUniformLocation(program_to_use, "cascade_planes_object_space");
    glUniform4fv(cascade_planes_object_space_id, 3, &planes_in_object_space[0].normal.x);

    const Matrix4D &shadow_0 = cascade_mapping.world_space_to_0th_cascade_texture_space;
    const GLint m_0_shadow_id = glGetUniformLocation(program_to_use, "m_0_shadow");
    glUniformMatrix4fv(m_0_shadow_id, 1, GL_FALSE, &shadow_0[0].x);


    const GLint cascade_scale_id = glGetUniformLocation(program_to_use, "cascade_scale");
    glUniform3fv(cascade_scale_id, 3, &cascade_mapping.scales[0].x);


    const GLint cascade_offset_id = glGetUniformLocation(program_to_use, "cascade_offset");
    glUniform3fv(cascade_offset_id, 3, &cascade_mapping.offsets[0].x);

    const GLint shadow_offset_id = glGetUniformLocation(program_to_use, "shadow_offset");
    const float d = 3.0f / (16 * Screen_Texture.shadow_map_size);
    const Vector4D offets[2] = {
        {-d, -3 * d, 3 * d, -d},
        {d, 3 * d, -3 * d, d}
    };
    glUniform4fv(shadow_offset_id, 2, &offets[0].x);

    //glUniform1i(shadow_map_id, 3);


    assert(mesh.index_count <= INT_MAX); // this should never happen
    glDrawElements(GL_TRIANGLES, static_cast<int>(mesh.index_count),GL_UNSIGNED_INT, nullptr);
}

//TODO this probably should be generalized in on a per light basis
// skipped for now till we get cascaded shadow maps in
void Render_Draw_Commands_To_Shadow_Depth_Buffer(int cascade_index) {
    assert("There should be directional lights" && Directional_Lights.num_of_light >0);
    constexpr int directional_light_index = 0;
    glUseProgram(Screen_Texture.shadow_map_program);


    // TODO at some point we should stop doing uniform id fetches per frame
    const GLint model_matrix_id = glGetUniformLocation(Screen_Texture.shadow_map_program, "model_matrix");
    const GLint light_space_matrix_index_id = glGetUniformLocation(Screen_Texture.shadow_map_program, "light_space_matrix_index");

    assert("Uniform should be found"&& light_space_matrix_index_id !=-1);

    const int light_space_matrix_index = Calculate_Light_Space_Matrix_Index(cascade_index, directional_light_index);

    glUniform1i(light_space_matrix_index_id, light_space_matrix_index);

    for (int i = 0; i < Vector_DrawCommand_Length(DrawCommands); ++i) {
        const DrawCommand draw_command = DrawCommands->data[i];
        const Matrix4D model_matrix = calculate_model_matrix_from_transform(draw_command.Transform);
        glUniformMatrix4fv(model_matrix_id, 1, GL_FALSE, &model_matrix[0].x);
        switch (draw_command.Type) {
            case DrawCommandType::None: {
                assert("Shouldn't issue a no op command" && 0);
                break;
            }
            case DrawCommandType::Mesh: {
                const Mesh mesh = Meshes->data[draw_command.Draw_Entity_Id];
                glBindVertexArray(mesh.VAO);
                glDrawElements(GL_TRIANGLES, static_cast<int>(mesh.index_count),GL_UNSIGNED_INT, nullptr);
                break;
            }
            case DrawCommandType::Static_Model: {
                const Model model = Models->data[draw_command.Draw_Entity_Id];
                for (size_t j = 0; j < model.mesh_count; ++j) {
                    const Mesh mesh = Meshes->data[model.mesh_ids[j]];
                    glBindVertexArray(mesh.VAO);
                    assert(mesh.index_count <= INT_MAX); // this should never happen
                    glDrawElements(GL_TRIANGLES, static_cast<int>(mesh.index_count),GL_UNSIGNED_INT, nullptr);
                }
                break;
            }
            // do some BS HERE
            case DrawCommandType::Skeletal_Model: {
                // TODO fix the shadow pass later!
                continue;
                const Model model = Models->data[draw_command.Draw_Entity_Id];
                for (size_t j = 0; j < model.mesh_count; ++j) {
                    const Mesh mesh = Meshes->data[model.mesh_ids[j]];
                    glBindVertexArray(mesh.VAO);
                    assert(mesh.index_count <= INT_MAX); // this should never happen
                    glDrawElements(GL_TRIANGLES, static_cast<int>(mesh.index_count),GL_UNSIGNED_INT, nullptr);
                }
                break;
            }
            case DrawCommandType::Mesh_Unshaded: {
                // we don't care to provide shadow for things that are unshaded
                // TODO we can probably expand expand this type a bit in the sense that we could have things not receiving light but casting shadows
            }
        }
    }
}

void Draw_Mesh_Unshaded(const int mesh_id, const Transform &transform, const Vector3D color) {
    const Mesh unshaded_mesh = UnshadedMeshes->data[mesh_id];
    const unsigned int program_to_use = unshaded_mesh.program_id;
    glUseProgram(program_to_use);

    // this means all programs need this uniform
    const GLint voxel_color = glGetUniformLocation(program_to_use, "voxel_color");
    const GLuint diffuse_texture_id = unshaded_mesh.diffuse_texture_id == -1
                                          ? defaultTexture
                                          : Textures->data[unshaded_mesh.diffuse_texture_id].texture_id;


    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, diffuse_texture_id);
    glBindVertexArray(unshaded_mesh.VAO);

    const Vector4D color_4{color.x, color.y, color.z, 1};
    glUniform4fv(voxel_color, 1, &color_4.x);

    const Matrix4D model_matrix = calculate_model_matrix_from_transform(transform);
    const GLint model_matrix_id = glGetUniformLocation(program_to_use, "model_matrix");
    glUniformMatrix4fv(model_matrix_id, 1, GL_FALSE, &model_matrix[0].x);

    assert(unshaded_mesh.index_count <= INT_MAX); // this should never happen
    glDrawElements(GL_TRIANGLES, static_cast<int>(unshaded_mesh.index_count),GL_UNSIGNED_INT, nullptr);
}

void SendScreenTextureDataToTheGPU() {
    glGenVertexArrays(1, &Screen_Texture.VAO);
    glBindVertexArray(Screen_Texture.VAO);


    glGenBuffers(1, &Screen_Texture.VBO);
    glBindBuffer(GL_ARRAY_BUFFER, Screen_Texture.VBO);

    constexpr auto vertice_count = quad::vertices_count_uv_single_faced_ndc;
    constexpr auto vertices = quad::vertex_data_uv_1_part_texture_single_faced_ndc;
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * vertice_count, vertices, GL_STATIC_DRAW);

    constexpr int float_per_vertex = 5;
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, float_per_vertex * sizeof(float), nullptr);

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, float_per_vertex * sizeof(float),
                          reinterpret_cast<void *>(3 * sizeof(float)));

    constexpr auto indices = quad::vertex_indices_uvs_single_faced_ndc;
    constexpr auto indices_count = quad::vertex_indices_count_uv_single_faced_ndc;

    Screen_Texture.IndexCount = indices_count;

    glGenBuffers(1, &Screen_Texture.VBE);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, Screen_Texture.VBE);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint32_t) * indices_count, indices, GL_STATIC_DRAW);
}

void Initialize_Cursor(int game_resolution_width, int game_resolution_height) {
    cursor_program = InitializeProgram("cursor_program");
    const GLint cursor_color_uniform = glGetUniformLocation(cursor_program, "cursor_color");

    constexpr Vector4D cursor_color(1, 0, 0, 1);
    glUseProgram(cursor_program);
    glUniform4fv(cursor_color_uniform, 1, &cursor_color.x);

    const float centerX = static_cast<float>(game_resolution_width) / 2.0f;
    const float centerY = static_cast<float>(game_resolution_height) / 2.0f;
    const float cursor[12] = {
        normalize_coord(centerX - 10, static_cast<float>(game_resolution_width)),
        normalize_coord(centerY, static_cast<float>(game_resolution_height)),
        1.0f,

        normalize_coord(centerX + 10, static_cast<float>(game_resolution_width)),
        normalize_coord(centerY, static_cast<float>(game_resolution_height)),
        1.0f,

        normalize_coord(centerX, static_cast<float>(game_resolution_width)),
        normalize_coord(centerY - 10, static_cast<float>(game_resolution_height)),
        1.0f,

        normalize_coord(centerX, static_cast<float>(game_resolution_width)),
        normalize_coord(centerY + 10, static_cast<float>(game_resolution_height)),
        1.0f,
    };


    glGenVertexArrays(1, &cursor_vao);
    glGenBuffers(1, &cursor_vbo);

    glBindVertexArray(cursor_vao);

    // Bind and set VBO
    glBindBuffer(GL_ARRAY_BUFFER, cursor_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 12, cursor, GL_STATIC_DRAW);

    // Define the vertex attributes (position)
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    // Unbind the VAO
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}


// Vertex Shader source code
float normalize_coord(const float value, const float max) {
    return 2 * value / max - 1;
}

void Set_Resolution_Params(const int new_screen_width, const int new_screen_height) {
    ProjectionParams.aspect_ratio = static_cast<float>(new_screen_width) / static_cast<float>(new_screen_height);
    auto m = PerspectiveProjectionMatrix(ProjectionParams.FOV, ProjectionParams.Z_near, ProjectionParams.Z_far, ProjectionParams.aspect_ratio);

    glBindBuffer(GL_UNIFORM_BUFFER, ViewMatricesBlock);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(Matrix4D), &m[0].x);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    Screen_Texture.Height = new_screen_height;
    Screen_Texture.Width = new_screen_width;

    const float s = ProjectionParams.aspect_ratio;
    const float g = 1 / tan(DegreeToRadians(ProjectionParams.FOV) * 0.5f);


    // TODO we can probably make this its own function but in practice this update goes together anyways so this is not a huge deal
    // resolution params would require recalculating those
    // but what can you do
    const int shadow_map_size = Screen_Texture.shadow_map_size;
    for (int cascade_index = 0; cascade_index < SHADOW_CASCADE_COUNT; ++cascade_index) {
        frustum_split &frustum_split = frustum_splits[cascade_index];
        const float a = frustum_split.near;
        const float b = frustum_split.far;
        // get near and far plane corners for the shadow cascade in camera space( main camera space ;)
        frustum_split.camera_space_corners[0] = {a * s / g, a / g, a}; // + +
        frustum_split.camera_space_corners[1] = {a * s / g, -a / g, a}; // +-
        frustum_split.camera_space_corners[2] = {-a * s / g, -a / g, a}; // --
        frustum_split.camera_space_corners[3] = {-a * s / g, a / g, a}; // -+

        frustum_split.camera_space_corners[4] = {b * s / g, b / g, b};
        frustum_split.camera_space_corners[5] = {b * s / g, -b / g, b};
        frustum_split.camera_space_corners[6] = {-b * s / g, -b / g, b};
        frustum_split.camera_space_corners[7] = {-b * s / g, b / g, b};

        const Vector3D v_0 = frustum_split.camera_space_corners[0];
        const Vector3D v_4 = frustum_split.camera_space_corners[4];
        const Vector3D v_6 = frustum_split.camera_space_corners[6];

        // calculate the max diameter of this particular frustum in camera space
        const float v0_to_v6 = magnitude(v_0 - v_6);
        const float v4_to_v6 = magnitude(v_4 - v_6);

        // we can store this
        const float max_diameter = math_ops::ceil_f(math_ops::max_f(v0_to_v6, v4_to_v6));

        // and this
        // find the texel size for this particular shadow layer using the diameter
        const float texel_size = max_diameter / shadow_map_size;

        frustum_split.shadow_map_size_d = max_diameter;
        frustum_split.physica_texel_size_t = texel_size;
    }
}

void Set_Camera_Params() {
    const auto camera_matrix_inverse = CameraLookAtMatrix(*SceneCamera);
    const auto camera_matrix = inverse(camera_matrix_inverse);

    SceneCamera->Camera_Matrix = camera_matrix;
    SceneCamera->Camera_Matrix_Inverse = camera_matrix_inverse;


    glBindBuffer(GL_UNIFORM_BUFFER, ViewMatricesBlock);


    glBufferSubData(GL_UNIFORM_BUFFER, sizeof(Matrix4D), sizeof(Matrix4D), &camera_matrix_inverse[0].x);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    CalculateCascadeFrontPlanes(camera_matrix);
}

static int Calculate_Light_Space_Matrix_Index(int cascade_index, const int directional_light_index) {
    return directional_light_index * SHADOW_CASCADE_COUNT + cascade_index;
}


// TODO we need to actually decide whether we need more than 1 directional light per scene
// camera changes? we need to recalculate
// fov , znear or zfar chagnes ? we need to recalclate
// as a result this is called once we register our single directional right OR when either of the above applies
// in theory this means that we could doubly calculate, in practice both applying is something that is not bound to change because either the camera is moving OR the user is chaning window size
void Calculate_Directional_Light_MVP_Matrix(int light_index) {
    assert(SceneCamera && "Camera should be initialized");
    //TODO  we probably need to find a way to make sure that projection params are also initialized
    const Matrix4D &light_matrix_inverse = Directional_Lights_Matrices.Light_Space_Matrix_Inverse[light_index];
    const Matrix4D camera_matrix = SceneCamera->Camera_Matrix;

    typedef struct Bounding_Box {
        Vector3D min{};
        Vector3D max{};
    } Bounding_Box;

    const Matrix4D camera_space_to_light_space = light_matrix_inverse * camera_matrix;

    constexpr int camera_corners = 8;
    Vector3D light_space_vertices[SHADOW_CASCADE_COUNT * camera_corners];
    Bounding_Box bounding_box_light_space[SHADOW_CASCADE_COUNT];

    for (int cascade_index = 0; cascade_index < SHADOW_CASCADE_COUNT; ++cascade_index) {
        frustum_split &frustum_split = frustum_splits[cascade_index];

        // convert the near and far frustum plane points to light space
        for (int j = 0; j < camera_corners; ++j) {
            const Vector3D camera_corner = frustum_split.camera_space_corners[j];
            const Vector4D transformed_vertice = camera_space_to_light_space * Vector3D_To_Vector4D(camera_corner, 1);
            light_space_vertices[cascade_index * camera_corners + j] = {
                transformed_vertice.x,
                transformed_vertice.y,
                transformed_vertice.z
            };
        }

        // calculate the bounding box that encloses all those points
        Vector3D &bb_min = bounding_box_light_space[cascade_index].min;
        Vector3D &bb_max = bounding_box_light_space[cascade_index].max;

        bb_min = {FLT_MAX,FLT_MAX,FLT_MAX};
        bb_max = {-FLT_MAX, -FLT_MAX, -FLT_MAX};


        for (int j = 0; j < camera_corners; ++j) {
            const Vector3D &light_space_vertice = light_space_vertices[cascade_index * camera_corners + j];

            if (bb_min.x > light_space_vertice.x) {
                bb_min.x = light_space_vertice.x;
            }

            if (bb_min.y > light_space_vertice.y) {
                bb_min.y = light_space_vertice.y;
            }

            if (bb_min.z > light_space_vertice.z) {
                bb_min.z = light_space_vertice.z;
            }

            if (bb_max.x < light_space_vertice.x) {
                bb_max.x = light_space_vertice.x;
            }

            if (bb_max.y < light_space_vertice.y) {
                bb_max.y = light_space_vertice.y;
            }

            if (bb_max.z < light_space_vertice.z) {
                bb_max.z = light_space_vertice.z;
            }
        }

        frustum_split.bounding_box_z_min = bb_min.z;
        frustum_split.bounding_box_z_max = bb_max.z;

        //get the camera space position for this particular light (in light space)
        const float texel_size = frustum_split.physica_texel_size_t;
        const float x_camera_light_space = math_ops::floor_f_to_int((bb_max.x + bb_min.x) / (2 * texel_size)) * texel_size;
        const float y_camera_light_space = math_ops::floor_f_to_int((bb_max.y + bb_min.y) / (2 * texel_size)) * texel_size;
        const float z_camera_light_space = bb_min.z;

        const Vector3D camera_pos_light_space = {x_camera_light_space, y_camera_light_space, z_camera_light_space};
        frustum_split.camera_pos_light_space = camera_pos_light_space;

        // calculate an ortho projection matrix
        // we assume our camera is placed at 0 hence no translation
        const Matrix4D cascade_ortho_projection_matrix = Matrix4D{
            Vector4D{2 / frustum_split.shadow_map_size_d, 0, 0, 0},
            Vector4D{0, 2 / frustum_split.shadow_map_size_d, 0, 0},
            Vector4D{0, 0, 1 / (bb_max.z - bb_min.z), 0},
            Vector4D{0, 0, 0, 1}
        };

        // calculate a world space to cascade camera space
        const Matrix4D world_space_to_cascade_camera_space = {
            light_matrix_inverse[0],
            light_matrix_inverse[1],
            light_matrix_inverse[2],
            Vector3D_To_Vector4D(-camera_pos_light_space, 1)
        };

        // use both matrices to calculate the MV matrix for any world object
        Directional_Lights.MVP_Matrix_per_cascade[Calculate_Light_Space_Matrix_Index(cascade_index, light_index)] =
                cascade_ortho_projection_matrix * world_space_to_cascade_camera_space;
    }

    const frustum_split &cascade_0 = frustum_splits[0];
    const Vector3D camera_pos_light_space_0_cascade = cascade_0.camera_pos_light_space;

    // calculate a world space to cascade camera space
    const Matrix4D world_space_to_0_cascade_space = {
        light_matrix_inverse[0],
        light_matrix_inverse[1],
        light_matrix_inverse[2],
        Vector3D_To_Vector4D(-camera_pos_light_space_0_cascade, 1)
    };

    const float d_cascade_0 = cascade_0.shadow_map_size_d;
    const float diameter_inverse = 1.0f / d_cascade_0;
    const float z_diff_0_cascade = cascade_0.bounding_box_z_max - cascade_0.bounding_box_z_min;
    const float z_dif_inverse = 1.0f / z_diff_0_cascade;

    Matrix4D P_shadow_0_cascade = {
        Vector4D{diameter_inverse, 0, 0, 0},
        Vector4D{0, diameter_inverse, 0, 0},
        Vector4D{0, 0, z_dif_inverse, 0},
        Vector4D{0.5, 0.5, 0, 1}
    };

    // we have this nice matrix C_k
    cascade_mapping.world_space_to_0th_cascade_texture_space = P_shadow_0_cascade * world_space_to_0_cascade_space;

    const float s_0_x = camera_pos_light_space_0_cascade.x;
    const float s_0_y = camera_pos_light_space_0_cascade.y;
    const float s_0_z = camera_pos_light_space_0_cascade.z;

    for (int i = 1; i < SHADOW_CASCADE_COUNT; ++i) {
        frustum_split &s = frustum_splits[i];
        const float d_cascade_k = s.shadow_map_size_d;
        const float z_diff_cascade_k = s.bounding_box_z_max - s.bounding_box_z_min;

        const float x_scale = d_cascade_0 / d_cascade_k;
        const float y_scale = d_cascade_0 / d_cascade_k;
        const float z_scale = z_diff_0_cascade / z_diff_cascade_k;

        cascade_mapping.scales[i - 1] = {x_scale, y_scale, z_scale};

        const Vector3D &camera_pos_s_k_cascade = s.camera_pos_light_space;
        const float s_k_x = camera_pos_s_k_cascade.x;
        const float s_k_y = camera_pos_s_k_cascade.y;
        const float s_k_z = camera_pos_s_k_cascade.z;


        const float offset_x = (s_0_x - s_k_x) / d_cascade_k - d_cascade_0 / (2 * d_cascade_k) + 0.5f;
        const float offset_y = (s_0_y - s_k_y) / d_cascade_k - d_cascade_0 / (2 * d_cascade_k) + 0.5f;
        const float offset_z = (s_0_z - s_k_z) / z_diff_cascade_k;

        cascade_mapping.offsets[i - 1] = {offset_x, offset_y, offset_z};
    }

    // we now need 3 more things and we can call it a day.
}

void CalculateCascadeFrontPlanes(const Matrix4D &camera_matrix) {
    const Vector4D c = camera_matrix[3];
    const Vector4D plane_normal = camera_matrix[2];

    for (int i = 1; i < SHADOW_CASCADE_COUNT; ++i) {
        const frustum_split &previous_partition = frustum_splits[i - 1];
        const frustum_split &current_partition = frustum_splits[i];
        const float plane_w = -dot(c, plane_normal) - current_partition.near;

        float plane_scale = 1 / (previous_partition.far - current_partition.near);
        const Plane p = {plane_normal.x * plane_scale, plane_normal.y * plane_scale, plane_normal.z * plane_scale, plane_w * plane_scale};

        cascade_mapping.frustum_front_plane_world_space[i - 1] = p;
    }
}

int RegisterTextureFromData(const TextureData &texture_data, Texture_Parameters parameters) {
    assert(texture_data.nrChannels != nil_texture.nrChannels);

    TextureType loaded_format = texture_data.nrChannels == 3 ? TextureType::RGB : TextureType::RGB_ALPHA;
    TextureType internal_format = loaded_format;

    if (parameters.convert_from_srgb_to_linear_space) {
        internal_format = loaded_format == TextureType::RGB ? TextureType::SRGB : TextureType::SRGB_ALPHA;
    }

    const int id = Vector_Texture_Length(Textures);
    const Texture t{
        id,
        texture_data.width,
        texture_data.height,
        loaded_format,
        internal_format,
        texture_data.bytes,
        const_cast<char*>(texture_data.texture_name),
        parameters.wrap_mode_s,
        parameters.wrap_mode_t
    };

    Vector_Texture_Add(Textures, t);

    return id;
}
