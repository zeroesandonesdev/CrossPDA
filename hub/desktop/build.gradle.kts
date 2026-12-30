import org.jetbrains.compose.desktop.application.dsl.TargetFormat

plugins {
    alias(libs.plugins.kotlin.jvm)
    alias(libs.plugins.kotlin.compose)
    alias(libs.plugins.compose.multiplatform)
}

kotlin {
    jvmToolchain(17)
}

dependencies {
    implementation(project(":shared"))
    implementation(compose.desktop.currentOs)
    // skin.json and options.json (design D5); pinned in the version catalog.
    implementation(libs.kotlinx.serialization.json)
    // Windows only (design D17): the accent colour and light or dark from the registry. JNA core
    // (Apache-2.0 or LGPL-2.1, our choice: Apache-2.0), about 2 MB; never loaded on Linux.
    implementation(libs.jna)
    testImplementation(kotlin("test"))
    @OptIn(org.jetbrains.compose.ExperimentalComposeLibrary::class)
    testImplementation(compose.uiTest)
    // The shared tests' fake device (SyncHarness), for the hub-app sync scenarios (task 9.4).
    testImplementation(files(rootProject.layout.projectDirectory.dir("shared/build/classes/kotlin/jvm/test")).builtBy(":shared:compileTestKotlinJvm"))
}

tasks.test {
    useJUnitPlatform()
    // UI tests open the shared fixture stores in place (design D1).
    val fixtures = rootProject.projectDir.resolve("../test/pim_fixtures")
    systemProperty("pimFixtures", fixtures.canonicalPath)
    inputs.dir(fixtures).withPropertyName("pimFixtures").withPathSensitivity(PathSensitivity.RELATIVE)
    systemProperty("java.awt.headless", "true")
    testLogging {
        events("failed")
        exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL
    }
}

// The window icon comes from icons/icon.png (icons/make_icons.py regenerates it from icon.svg).
tasks.processResources {
    from("icons") { include("icon.png") }
}

// Build settings the app reads at run time (configuredReleasesUrl in FirmwareReleases.kt).
val hubSettings by tasks.registering(WriteProperties::class) {
    destinationFile.set(layout.buildDirectory.file("hub-settings/hub-settings.properties"))
    property("releasesUrl", providers.gradleProperty("hub.releasesUrl").getOrElse(""))
}
tasks.processResources { from(hubSettings) }

// The Windows packages' own files, in the app's resources folder (windows-x64 is copied only into
// Windows packages). The packages read it as $APPDIR/resources (compose.application.resources.dir).
// - JNA's dispatch library, unpacked from its jar at build time, so it isn't unpacked to %TEMP% at
//   each start. useBundledJnaDispatch() points JNA at it; without it JNA unpacks its own copy.
// - esptool for "Update firmware..." (hub-firmware-update D1): the folder -Phub.esptoolDir names,
//   which packaging/windows/get-esptool.ps1 fills (the checked esptool.exe, its licence, source and
//   notices, esptool.cfg). A Windows MSI without it fails unless -Phub.noEsptool=true is given.
val esptoolDir: String? = providers.gradleProperty("hub.esptoolDir").orNull
if (esptoolDir != null && !File(esptoolDir, "esptool.exe").isFile) {
    throw GradleException("hub.esptoolDir has no esptool.exe: $esptoolDir")
}
val noEsptool = providers.gradleProperty("hub.noEsptool").orNull == "true"
tasks.matching { it.name.startsWith("package") && it.name.contains("Msi") }.configureEach {
    doFirst {
        if (esptoolDir == null && !noEsptool) {
            throw GradleException("A Windows package needs esptool: give -Phub.esptoolDir=<folder> (packaging/windows/get-esptool.ps1 fills it), or -Phub.noEsptool=true to build one without it")
        }
    }
}
val windowsAppResources by tasks.registering(Sync::class) {
    val jar = configurations.runtimeClasspath.map { cp -> cp.filter { it.name.startsWith("jna-") && it.name.endsWith(".jar") } }
    from(jar.map { files -> files.map { zipTree(it) } }) {
        include("com/sun/jna/win32-x86-64/jnidispatch.dll")
        eachFile { path = "windows-x64/$name" }
        includeEmptyDirs = false
    }
    esptoolDir?.let { dir -> from(dir) { into("windows-x64/esptool") } }
    into(layout.buildDirectory.dir("app-resources"))
}

compose.desktop {
    application {
        mainClass = "org.crosspda.hub.desktop.MainKt"
        // IPv4 sockets: Java's default dual-stack listeners aren't forwarded by WSL2's localhost
        // forwarding (NAT mode), and the device only speaks IPv4.
        jvmArgs += "-Djava.net.preferIPv4Stack=true"
        nativeDistributions {
            // Only Windows builds copy windows-x64; the folder is empty in the Linux package, as before.
            appResourcesRootDir.set(windowsAppResources.map { layout.buildDirectory.dir("app-resources").get() })
            targetFormats(TargetFormat.Msi, TargetFormat.Deb)
            packageName = "CrossPDA Hub"
            packageVersion = providers.gradleProperty("hub.version").get()
            // Windows shows this as the program name (the exe's file description), in the firewall prompt too.
            description = "CrossPDA Hub"
            vendor = "CrossPDA"
            copyright = "CrossPDA contributors"
            licenseFile = rootProject.file("../LICENSE")
            // From :desktop:suggestRuntimeModules (jdeps). TLS and the pairing maths use
            // BouncyCastle's own code, so no JDK crypto provider module is needed.
            // jdk.accessibility: Windows screen readers (Java Access Bridge), loaded by reflection.
            modules("java.instrument", "java.naming", "java.sql", "jdk.unsupported", "jdk.accessibility")
            windows {
                iconFile = project.file("icons/icon.ico")
                menu = true
                menuGroup = "CrossPDA"
                shortcut = true
                dirChooser = true
                // Installs for the current user (under %LOCALAPPDATA%), so no administrator rights.
                perUserInstall = true
                // Fixed for ever: an installer with the same UUID upgrades the installed copy.
                upgradeUuid = "599a2950-e7c1-4965-8403-ee03e891df81"
            }
            linux {
                iconFile = project.file("icons/icon.png")
                packageName = "crosspda-hub"
                menuGroup = "Office"
                shortcut = true
                debMaintainer = "zeroesandonesdev@users.noreply.github.com"
                appCategory = "office"
            }
        }
    }
}
