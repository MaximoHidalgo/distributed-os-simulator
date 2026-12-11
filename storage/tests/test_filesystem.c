#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/filesystem.h"
#include "../src/journal.h"
#include <cspecs/cspec.h>

#ifdef __INTELLISENSE__
    #undef context
    #define context(name) void cspec_context_##name()
    #undef describe
    #define describe(desc) 
    #undef before
    #define before 
    #undef after
    #define after 
    #undef it
    #define it(desc) 
    #undef end
    #define end 
#endif

context(test_storage_filesystem) {
    describe("Pruebas del Filesystem FAT de Storage") {
        t_filesystem* fs;
        t_journal* j;
        const char* path_fs = "/tmp/test_storage_fs.bin";
        const char* path_journal = "/tmp/test_storage_fs_jrn.log";

        before {
            unlink(path_fs);
            unlink(path_journal);
            // 64 bloques, 64 bytes por bloque, 2 bloques para directorio, retardo 0
            fs = filesystem_inicializar(path_fs, 64, 64, 2, 0);
            j = journal_inicializar(path_journal, 0, NULL);
            filesystem_asignar_journal(fs, j);
        } end

        after {
            if (fs != NULL) {
                filesystem_destruir(fs);
            }
            if (j != NULL) {
                journal_destruir(j);
            }
            unlink(path_fs);
            unlink(path_journal);
        } end

        it("filesystem_inicializar y filesystem_obtener_superbloque formatean firma y bloques") {
            should_ptr(fs) not be null;

            t_superbloque sb;
            bool ok = filesystem_obtener_superbloque(fs, &sb);
            should_bool(ok) be truthy;
            should_int(memcmp(sb.firma, "FAT32_TRAIN", 11)) be equal to(0);
            should_long((long)sb.tam_bloque) be equal to(64L);
            should_long((long)sb.cant_bloques) be equal to(64L);
            should_long((long)sb.bloques_directorio) be equal to(2L);
        } end

        it("guardar y cargar checkpoint de un solo bloque") {
            char datos[] = "TEST_CHECKPOINT_DATA_1234";
            uint32_t tam = strlen(datos) + 1;

            bool guardado = filesystem_guardar_checkpoint(fs, "CP_01", datos, tam);
            should_bool(guardado) be truthy;

            void* cargado = NULL;
            uint32_t tam_cargado = 0;
            bool leido = filesystem_cargar_checkpoint(fs, "CP_01", &cargado, &tam_cargado);

            should_bool(leido) be truthy;
            should_long((long)tam_cargado) be equal to((long)tam);
            should_string((char*)cargado) be equal to(datos);

            free(cargado);
        } end

        it("guardar y cargar checkpoint multi-bloque que atraviesa cadenas de la FAT") {
            // Con tam_bloque = 64, 150 bytes ocupan 3 bloques (64 + 64 + 22)
            char datos[150];
            memset(datos, 'Z', sizeof(datos));
            datos[149] = '\0';

            bool guardado = filesystem_guardar_checkpoint(fs, "CP_MULTI", datos, 150);
            should_bool(guardado) be truthy;

            void* cargado = NULL;
            uint32_t tam_cargado = 0;
            bool leido = filesystem_cargar_checkpoint(fs, "CP_MULTI", &cargado, &tam_cargado);

            should_bool(leido) be truthy;
            should_long((long)tam_cargado) be equal to(150L);
            should_int(memcmp(datos, cargado, 150)) be equal to(0);

            free(cargado);
        } end

        it("eliminar checkpoint libera entrada y bloques") {
            char datos[] = "DATA_TO_DELETE";
            filesystem_guardar_checkpoint(fs, "CP_DEL", datos, strlen(datos) + 1);

            bool eliminado = filesystem_eliminar_checkpoint(fs, "CP_DEL");
            should_bool(eliminado) be truthy;

            // Intentar cargar luego de eliminar debe retornar false
            void* cargado = NULL;
            uint32_t tam = 0;
            bool leido = filesystem_cargar_checkpoint(fs, "CP_DEL", &cargado, &tam);
            should_bool(leido) be falsey;
        } end

        it("cargar checkpoint inexistente retorna false") {
            void* cargado = NULL;
            uint32_t tam = 0;
            bool leido = filesystem_cargar_checkpoint(fs, "NO_EXISTE", &cargado, &tam);
            should_bool(leido) be falsey;
        } end

        it("eliminar checkpoint inexistente retorna false") {
            bool eliminado = filesystem_eliminar_checkpoint(fs, "ARCHIVO_FANTASMA");
            should_bool(eliminado) be falsey;
        } end

        it("filesystem_cat visualiza datos de archivo existente y falla si no existe") {
            char texto[] = "HELLO_STORAGE_FAT";
            filesystem_guardar_checkpoint(fs, "CP_CAT", texto, strlen(texto) + 1);

            bool ok_cat = filesystem_cat(fs, "CP_CAT", 5);
            should_bool(ok_cat) be truthy;

            bool fail_cat = filesystem_cat(fs, "NO_EXISTE", 10);
            should_bool(fail_cat) be falsey;
        } end

        it("Sobreescritura de checkpoint actualiza tamaño y contenido") {
            char datos1[] = "VERSION_1";
            filesystem_guardar_checkpoint(fs, "CP_OVERWRITE", datos1, strlen(datos1) + 1);

            char datos2[] = "VERSION_2_EXTENDIDA_CON_MUCHOS_MAS_BYTES_PARA_PROBAR_ACTUALIZACION";
            uint32_t tam2 = strlen(datos2) + 1;
            bool ok_over = filesystem_guardar_checkpoint(fs, "CP_OVERWRITE", datos2, tam2);
            should_bool(ok_over) be truthy;

            void* cargado = NULL;
            uint32_t tam_cargado = 0;
            bool leido = filesystem_cargar_checkpoint(fs, "CP_OVERWRITE", &cargado, &tam_cargado);
            should_bool(leido) be truthy;
            should_long((long)tam_cargado) be equal to((long)tam2);
            should_string((char*)cargado) be equal to(datos2);

            free(cargado);
        } end

        it("Guardar checkpoint cuando no hay bloques de datos suficientes retorna false y marca error FAT") {
            // El filesystem de test tiene 64 bloques de 64 bytes (aprox 3500 bytes de datos disponibles)
            // Intentamos guardar un archivo gigante de 10000 bytes
            char* datos_gigantes = calloc(1, 10000);
            bool guardado = filesystem_guardar_checkpoint(fs, "CP_GIGANTE", datos_gigantes, 10000);

            should_bool(guardado) be falsey;
            should_int(filesystem_obtener_ultimo_error(fs)) be equal to(FILESYSTEM_ERROR_FAT);

            free(datos_gigantes);
        } end
    } end
}

