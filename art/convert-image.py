import os
import sys
from PIL import Image

# Install PIL with "pip install pillow"

def resize_and_paste(image_path, background_color=(255, 255, 255), size=(16, 16)):
    image = Image.open(image_path).convert("RGBA")
    image = image.resize(size, Image.Resampling.LANCZOS)
    #image = image.resize(size, Image.ANTIALIAS)

    background = Image.new("RGBA", size, background_color)
    background.paste(image, (0, 0), image)
    
    return background

def create_sprite_sheet(image_folder, output_path, tile_size=(16, 16), sheet_size=(16, 16)):
    images = [f for f in os.listdir(image_folder) if f.endswith('.png')]
    num_images = len(images)

    # Needs to write out the name plus index of the image in the sprite sheet as a CSV
    # This will be used to generate the sprite sheet in the game
    with open(output_path + '.csv', 'w') as f:
        for index, image_file in enumerate(images):
            # Only write out the image file name without the extension
            image_file = os.path.splitext(image_file)[0]
            f.write(f"{image_file},{index}\n")
        
    sheet_width = tile_size[0] * sheet_size[0]
    sheet_height = tile_size[1] * sheet_size[1]
    
    sprite_sheet = Image.new("RGBA", (sheet_width, sheet_height), (255, 255, 255, 255))
    
    for index, image_file in enumerate(images):
        if index >= sheet_size[0] * sheet_size[1]:
            break
        
        image_path = os.path.join(image_folder, image_file)
        resized_image = resize_and_paste(image_path)
        
        x = (index % sheet_size[0]) * tile_size[0]
        y = (index // sheet_size[0]) * tile_size[1] + sheet_height // 2
        
        sprite_sheet.paste(resized_image, (x, y), resized_image)

    # Now add in the ascii characters to the top half of the sprite sheet
    ascii_sheet = Image.open("ascii.png")
    ascii_sheet = ascii_sheet.convert("RGBA")
    #ascii_sheet = ascii_sheet.resize((sheet_width, sheet_height//2), Image.Resampling.LANCZOS)
    sprite_sheet.paste(ascii_sheet, (0, 0), ascii_sheet)

    ## Needs to reduce the number of colors in the image to 128 colors
    sprite_sheet = sprite_sheet.convert("P", palette=Image.ADAPTIVE, colors=128)
    
    sprite_sheet.save(output_path, "PNG")

if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("Usage: python convert-image.py <input_folder> <output_file>")
        sys.exit(1)
    
    input_folder = sys.argv[1]
    output_file = sys.argv[2]
    
    create_sprite_sheet(input_folder, output_file)