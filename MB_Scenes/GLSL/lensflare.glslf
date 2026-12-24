//
// Fragment shader - Lens Flare
//
//	Post Processing Toolkit
//
//	Sergei <Neill3d> Solokhin 2018-2019
//
//	GitHub page - https://github.com/Neill3d/OpenMoBu
//	Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE
//
//	Special for Les Androids Associes
//

// musk's lense flare, modified by icecool.
// See the original at: https://www.shadertoy.com/view/4sX3Rs 

#version 140

in vec2 texCoord;
out vec4 FragColor;

//
// User effect port of the built-in Lens Flare (Post Processing Toolkit), the shader code below the
//  compatibility block is the same as in the built-in effect.
//  lensflare.glslf is the "Basic" flare, lensflare_bubble.glslf and lensflare_anamorphic.glslf are its variations,
//  turn on "Use Variations" on the effect object to switch between them.
//
//  Connect lights to the "light" property, the effect makes one pass (one flare) per light.
//  Without lights, one flare is drawn at "pos_x" / "pos_y".
//  A property with 0 uses the default value of the built-in effect (shown in the comments).
//

// system uniforms
uniform sampler2D inputSampler;
uniform sampler2D maskSampler;

uniform float	useMasking;
uniform float	upperClip;
uniform float	lowerClip;

uniform vec2	iResolution;
uniform float	iTime;			// system time in seconds
uniform float	iLocalTime;		// playback time in seconds

// a list of lights, one pass per light, the values are of the light of the current pass
uniform vec3	light_objects_screen;
uniform vec3	light_objects_color;
uniform float	light_objects_intensity;	// the light Intensity / 100, the default light is 1.0
uniform float	light_objects_connected;

// user properties
uniform float	amount_slider;			// 0..100, 0 is the default 100
uniform float	inner_slider;			// 0..100, 0 is the default 10
uniform float	outer_slider;			// 0..100, 0 is the default 50
uniform float	feather_slider;			// 0..100, 0 is the default 100
uniform float	border_width;			// 0 is the default 50
uniform float	keep_at_borders_flag;	// 1 turns off the fade to borders
uniform float	seed;					// 0 is the default 30 (bubble and anamorphic variations)
uniform float	time_speed;				// 0 is the default 100
uniform float	use_play_time_flag;		// 1 uses the playback time instead of the system time
uniform float	depth_attenuation_flag;	// 1 attenuates a flare by the light depth
uniform float	pos_x_slider;			// 0..100, a flare position without lights, 0 is the default 50
uniform float	pos_y_slider;			// 0..100, 0 is the default 50

float OrDefault(float value, float defaultValue)
{
	return (value != 0.0) ? value : defaultValue;
}

float FlareTime()
{
	float time = (use_play_time_flag > 0.0) ? iLocalTime : iTime;
	return 0.01 * OrDefault(time_speed, 100.0) * time;
}

// (screen u, v, depth, depth attenuation), the same as the built-in effect computes for a light
vec4 FlareLightPos()
{
	if (light_objects_connected > 0.0)
	{
		return vec4(light_objects_screen.xy, light_objects_screen.z, depth_attenuation_flag);
	}
	return vec4(0.01 * OrDefault(pos_x_slider, 50.0), 0.01 * OrDefault(pos_y_slider, 50.0), 1.0, 0.0);
}

// names of the built-in effect uniforms
#define sampler0		inputSampler
#define iTime			FlareTime()
#define light_pos		FlareLightPos()
// NOTE: the built-in effect uses the light color only, the port also scales a flare by the light intensity
#define tint			vec4(mix(vec3(1.0), light_objects_color * light_objects_intensity, light_objects_connected), 1.0)
#define amount			(0.01 * OrDefault(amount_slider, 100.0))
#define inner			(0.01 * OrDefault(inner_slider, 10.0))
#define outer			(0.01 * OrDefault(outer_slider, 50.0))
#define fadeToBorders	(1.0 - keep_at_borders_flag)
#define borderWidth		OrDefault(border_width, 50.0)
#define feather			(0.01 * OrDefault(feather_slider, 100.0))
#define flareSeed		OrDefault(seed, 30.0)










float noise(float t) //generating noise/pattern texture for dithering
{
	vec2 coord = vec2(t, t);
	float noiseX = ((fract(1.0-coord.s*(iResolution.x/2.0))*0.25)+(fract(coord.t*(iResolution.y/2.0))*0.75))*2.0-1.0;
	float noiseY = ((fract(1.0-coord.s*(iResolution.x/2.0))*0.75)+(fract(coord.t*(iResolution.y/2.0))*0.25))*2.0-1.0;
	
	//if (noise)
	//{
		noiseX = clamp(fract(sin(dot(coord ,vec2(12.9898,78.233))) * 43758.5453),0.0,1.0)*2.0-1.0;
		noiseY = clamp(fract(sin(dot(coord ,vec2(12.9898,78.233)*2.0)) * 43758.5453),0.0,1.0)*2.0-1.0;
	//}
	return noiseX; // vec2(noiseX,noiseY);
}

float noise(vec2 coord) //generating noise/pattern texture for dithering
{
	float noiseX = ((fract(1.0-coord.s*(iResolution.x/2.0))*0.25)+(fract(coord.t*(iResolution.y/2.0))*0.75))*2.0-1.0;
	float noiseY = ((fract(1.0-coord.s*(iResolution.x/2.0))*0.75)+(fract(coord.t*(iResolution.y/2.0))*0.25))*2.0-1.0;
	
	//if (noise)
	//{
		noiseX = clamp(fract(sin(dot(coord ,vec2(12.9898,78.233))) * 43758.5453),0.0,1.0)*2.0-1.0;
		noiseY = clamp(fract(sin(dot(coord ,vec2(12.9898,78.233)*2.0)) * 43758.5453),0.0,1.0)*2.0-1.0;
	//}
	return noiseX; // vec2(noiseX,noiseY);
}

vec3 lensflare(vec2 uv,vec2 pos)
{
	vec2 main = uv-pos;
	vec2 uvd = uv*(length(uv));
	
	float ang = atan(main.y, main.x);
	float dist=length(main); dist = pow(dist,.1);
	float n = noise(vec2((ang-iTime/9.0)*16.0,dist*32.0));
	
	float f0 = 1.0/(length(uv-pos)*16.0+1.0);
	
	f0 = f0+f0*(sin((ang+iTime/18.0 + noise(abs(ang)+n/2.0)*2.0)*12.0)*.1+dist*.1+.8);

	float f2 = max(1.0/(1.0+32.0*pow(length(uvd+0.8*pos),2.0)),.0)*00.25;
	float f22 = max(1.0/(1.0+32.0*pow(length(uvd+0.85*pos),2.0)),.0)*00.23;
	float f23 = max(1.0/(1.0+32.0*pow(length(uvd+0.9*pos),2.0)),.0)*00.21;
	
	vec2 uvx = mix(uv,uvd,-0.5);
	
	float f4 = max(0.01-pow(length(uvx+0.4*pos),2.4),.0)*6.0;
	float f42 = max(0.01-pow(length(uvx+0.45*pos),2.4),.0)*5.0;
	float f43 = max(0.01-pow(length(uvx+0.5*pos),2.4),.0)*3.0;
	
	uvx = mix(uv,uvd,-.4);
	
	float f5 = max(0.01-pow(length(uvx+0.2*pos),5.5),.0)*2.0;
	float f52 = max(0.01-pow(length(uvx+0.4*pos),5.5),.0)*2.0;
	float f53 = max(0.01-pow(length(uvx+0.6*pos),5.5),.0)*2.0;
	
	uvx = mix(uv,uvd,-0.5);
	
	float f6 = max(0.01-pow(length(uvx-0.3*pos),1.6),.0)*6.0;
	float f62 = max(0.01-pow(length(uvx-0.325*pos),1.6),.0)*3.0;
	float f63 = max(0.01-pow(length(uvx-0.35*pos),1.6),.0)*5.0;
	
	vec3 c = vec3(.0);
	
	c.r+=f2+f4+f5+f6; c.g+=f22+f42+f52+f62; c.b+=f23+f43+f53+f63;
	c+=vec3(f0);
	
	return c;
}

vec3 cc(vec3 color, float factor,float factor2) // color modifier
{
	float w = color.x+color.y+color.z;
	return mix(color,vec3(w)*factor,w*factor2);
}

void main (void)
{
	vec2 tx = texCoord.st;
	
	if (tx.y < upperClip || tx.y > lowerClip)
	{
		FragColor = texture2D(sampler0, tx);
		return;
	}
	
	vec4 color = texture2D( sampler0, tx ); 
	
	vec2 fragCoord = gl_FragCoord.xy;
	vec3 iMouse = vec3(light_pos.x * iResolution.x, light_pos.y * iResolution.y, light_pos.z);
	
	vec2 uv = fragCoord.xy / iResolution.xy - 0.5;
	uv.x *= iResolution.x/iResolution.y; //fix aspect ratio
	vec3 mouse = vec3(iMouse.xy/iResolution.xy - 0.5,iMouse.z-.5);
	float att = 1.0 - clamp(2.0 * (light_pos.z - 0.5), 0.0, 1.0);
	mouse.z = clamp(0.275 * log(100.0 * att), 0.0, 1.0);
	mouse.x *= iResolution.x/iResolution.y; //fix aspect ratio
	
	vec3 flareColor = lensflare(uv,mouse.xy); // vec3(1.4,1.2,1.0)
	
	flareColor = cc(flareColor,outer,inner); 
	flareColor *= tint.rgb;
	
	float f = mix(amount, amount * mouse.z, light_pos.w);
	
	if (fadeToBorders > 0.0)
	{
		float distToBorder = light_pos.x + borderWidth;
		distToBorder = min(distToBorder, iResolution.x + borderWidth - light_pos.x);
	
		distToBorder = min(distToBorder, light_pos.y + borderWidth);
		distToBorder = min(distToBorder, iResolution.y + borderWidth - light_pos.y);
	
		distToBorder *= 0.01;
		distToBorder = clamp(distToBorder, 0.0, 1.0);
		
		f *= smoothstep(0.0, feather, distToBorder);
	}
	
	//
	// masking 

	vec4 mask = vec4(0.0, 0.0, 0.0, 0.0);
	if (useMasking > 0.0)
	{
		mask = texture2D( maskSampler, tx );
	}
	color.rgb = mix(flareColor * f + color.rgb, color.rgb, mask.r * useMasking);
	FragColor = color;
}
