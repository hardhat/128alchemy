#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>
#include <stdio.h>

#define WIDTH 256
#define HEIGHT 128
#define TILE_SIZE 16

void draw_character(SDL_Renderer *renderer, TTF_Font *font, char ch, SDL_Color color, int x, int y) {
    // Special case for space character
    if (ch == ' ') {
        return;
    }
    //SDL_Surface *surface = TTF_RenderGlyph_Solid(font, ch, color);
    // Use the anti-aliased version instead
    SDL_Surface *surface = TTF_RenderGlyph_Blended(font, ch, color);
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    
    if (!surface || !texture)
    {
        fprintf(stderr, "Error: %s for character %c\n", SDL_GetError(), ch);
        return;
    }
    

    int text_width = surface->w;
    int text_height = surface->h;

    printf("Character: %c, Width: %d, Height: %d\n", ch, text_width, text_height);
    printf("Placing character %c at (0x%x, 9x%x)\n", ch, x, y);
    
    SDL_Rect dstrect = { x + (TILE_SIZE - text_width) / 2, y, text_width, text_height };
    SDL_RenderCopy(renderer, texture, NULL, &dstrect);
    
    SDL_FreeSurface(surface);
    SDL_DestroyTexture(texture);
}

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <font-file>\n", argv[0]);
        return 1;
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init Error: %s\n", SDL_GetError());
        return 1;
    }

    if (TTF_Init() != 0) {
        fprintf(stderr, "TTF_Init Error: %s\n", TTF_GetError());
        SDL_Quit();
        return 1;
    }

    // Create an offscreen bitmap and then a renderer for it
    SDL_Window *window = SDL_CreateWindow("Font Sprite Sheet", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, WIDTH, HEIGHT, SDL_WINDOW_HIDDEN);
    SDL_Renderer *renderer = SDL_CreateSoftwareRenderer(SDL_GetWindowSurface(window));
    
    if (!window || !renderer) {
        fprintf(stderr, "SDL_CreateWindow Error: %s\n", SDL_GetError());
        TTF_Quit();
        SDL_Quit();
        return 1;
    }
    // Empty the event queue
    SDL_Event event;
    while (SDL_PollEvent(&event)) {}

   TTF_Font *font = TTF_OpenFont(argv[1], TILE_SIZE-2);
    if (!font) {
        fprintf(stderr, "TTF_OpenFont Error: %s\n", TTF_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    SDL_Color black = { 0, 0, 0, 255 };
    SDL_Color dark_gold = { 184, 134, 11, 255 };
    SDL_Color white = { 255, 255, 255, 255 };

    SDL_SetRenderDrawColor(renderer, white.r, white.g, white.b, white.a);
    SDL_RenderClear(renderer);

    for (int i = 32; i < 127; ++i) {
        int x = (i % 16) * TILE_SIZE;
        int y = (i / 16) * TILE_SIZE;
        if ((i|32) >= 'a' && (i|32) <= 'z') {
            draw_character(renderer, font, (char)i, black, x, y-2);
        } else {
            draw_character(renderer, font, (char)i, dark_gold, x, y-2);
        }
    }

    SDL_RenderPresent(renderer);

    SDL_Surface *sheet = SDL_CreateRGBSurfaceWithFormat(0, WIDTH, HEIGHT, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_RGBA32, sheet->pixels, sheet->pitch);
    IMG_SavePNG(sheet, "ascii.png");

    SDL_FreeSurface(sheet);
    TTF_CloseFont(font);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();

    return 0;
}