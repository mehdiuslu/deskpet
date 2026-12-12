// shaders.h — sahnenin ışık shader'ı (GLSL 330), exe'ye gömülü.
// Güneş (gölgeli) + yarım küre ortam ışığı + 3 renkli nokta ışık + kenar (rim) ışığı
// + "unlit" (kendi ışığını yayan yüzeyler) + ACES ton eşleme.
#ifndef SHADERS_H
#define SHADERS_H

static const char *LIT_VS =
"#version 330\n"
"in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;\n"
"uniform mat4 mvp; uniform mat4 matModel; uniform mat4 matNormal;\n"
"uniform vec2 uvScale;\n"
"out vec3 fragPosition; out vec2 fragTexCoord; out vec4 fragColor; out vec3 fragNormal;\n"
"void main(){\n"
"  fragPosition = vec3(matModel*vec4(vertexPosition,1.0));\n"
"  fragTexCoord = vertexTexCoord*uvScale;\n"
"  fragColor = vertexColor;\n"
"  fragNormal = normalize(vec3(matNormal*vec4(vertexNormal,0.0)));\n"
"  gl_Position = mvp*vec4(vertexPosition,1.0);\n"
"}\n";

static const char *LIT_FS =
"#version 330\n"
"in vec3 fragPosition; in vec2 fragTexCoord; in vec4 fragColor; in vec3 fragNormal;\n"
"uniform sampler2D texture0; uniform vec4 colDiffuse;\n"
"uniform vec3 viewPos;\n"
"uniform vec3 sunDir; uniform vec3 sunColor;\n"
"uniform vec3 skyColor; uniform vec3 groundColor; uniform vec3 rimColor;\n"
"uniform vec3 pointPos[3]; uniform vec3 pointColor[3];\n"
"uniform mat4 lightVP; uniform sampler2D shadowMap; uniform int shadowRes; uniform int pcf;\n"
"uniform float unlit; uniform float exposure;\n"
"out vec4 finalColor;\n"
"float shadowAt(vec3 n, vec3 l){\n"
"  vec4 p = lightVP*vec4(fragPosition,1.0); p.xyz /= p.w; p.xyz = p.xyz*0.5+0.5;\n"
"  if(p.x<0.0||p.x>1.0||p.y<0.0||p.y>1.0||p.z>1.0) return 1.0;\n"
"  float bias = max(0.0025*(1.0-dot(n,l)), 0.0008);\n"
"  vec2 ts = 1.0/vec2(float(shadowRes)); float s = 0.0;\n"
"  for(int x=-pcf;x<=pcf;x++) for(int y=-pcf;y<=pcf;y++)\n"
"    s += (p.z-bias > texture(shadowMap, p.xy+ts*vec2(x,y)).r) ? 0.0 : 1.0;\n"
"  float k = float(2*pcf+1);\n"
"  return s/(k*k);\n"
"}\n"
"void main(){\n"
"  vec4 tex = texture(texture0, fragTexCoord)*colDiffuse*fragColor;\n"
"  vec3 albedo = pow(tex.rgb, vec3(2.2));\n"
"  vec3 n = normalize(fragNormal); if(!gl_FrontFacing) n = -n;\n"
"  vec3 v = normalize(viewPos-fragPosition);\n"
"  vec3 l = normalize(-sunDir);\n"
"  float ndl = max(dot(n,l),0.0);\n"
"  float sh = ndl > 0.0 ? shadowAt(n,l) : 0.0;\n"
"  vec3 h = normalize(l+v);\n"
"  vec3 col = albedo*sunColor*ndl*sh + sunColor*pow(max(dot(n,h),0.0),48.0)*0.25*sh;\n"
"  col += albedo*mix(groundColor, skyColor, n.y*0.5+0.5);\n"
"  for(int i=0;i<3;i++){\n"
"    vec3 d = pointPos[i]-fragPosition; float dist = length(d); vec3 L = d/dist;\n"
"    float att = 1.0/(1.0+0.25*dist*dist);\n"
"    col += albedo*pointColor[i]*max(dot(n,L),0.0)*att;\n"
"    col += pointColor[i]*pow(max(dot(n,normalize(L+v)),0.0),32.0)*att*0.2;\n"
"  }\n"
"  float rim = pow(1.0-max(dot(n,v),0.0), 3.0);\n"
"  col += rimColor*rim;\n"
"  col = mix(col, albedo*1.8, unlit);\n"
"  col *= exposure;\n"
"  col = (col*(2.51*col+0.03))/(col*(2.43*col+0.59)+0.14);\n"
"  finalColor = vec4(pow(clamp(col,0.0,1.0), vec3(1.0/2.2)), tex.a);\n"
"}\n";

// Gölge haritası geçişi: yalnızca derinlik yazılır, ışık hesabı yapılmaz.
static const char *DEPTH_VS =
"#version 330\n"
"in vec3 vertexPosition; uniform mat4 mvp;\n"
"void main(){ gl_Position = mvp*vec4(vertexPosition,1.0); }\n";

static const char *DEPTH_FS =
"#version 330\n"
"out vec4 finalColor;\n"
"void main(){ finalColor = vec4(1.0); }\n";

#endif
