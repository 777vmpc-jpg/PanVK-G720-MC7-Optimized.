#version 450
layout(set=0,binding=0) uniform Params { float width; float scale; } p;
layout(set=0,binding=1) uniform sampler2D tex;
layout(location=0) out vec4 color;
void main() { color = texture(tex, vec2((gl_FragCoord.x / p.width) * p.scale, 0.5)); }
